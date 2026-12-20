#include <algorithm>
#include <arpa/inet.h>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <map>
#include <netinet/in.h>
#include <string>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#include <vector>
#include <zlib.h>

namespace {

volatile sig_atomic_t gRunning = 1;
void onSignal(int) { gRunning = 0; }

struct Options {
    std::string bindIp = "0.0.0.0";
    uint16_t port = 6571;
    std::string msavPath;
    size_t chunkSize = 1024;
    uint8_t streamBeginId = 0;
    uint8_t streamChunkId = 1;
    uint8_t streamType = 2;      // WorldStream
    int worldBeginId = -1;       // >= 0: отправить WorldDataBegin перед стримом
    uint8_t keepAliveId = -2;     // ID / тип keepAlive в вашем билде
    int keepAliveIntervalSec = 5;
    bool useFeKeepAlive = true;  // 0xFE framing для framework keepAlive
    bool rawMsavPayload = false; // не пересжимать через zlib, слать как есть
};

struct StreamChunk {
    uint32_t id = 0;
    std::vector<uint8_t> data;
};

struct WorldStreamBundle {
    uint32_t uncompressedSize = 0;
    std::vector<uint8_t> wirePayload;
    std::vector<StreamChunk> chunks;
};

struct ClientSession {
    int fd = -1;
    uint32_t connId = 0;
    std::vector<uint8_t> rx;
    bool registered = false;
    bool worldSent = false;
    bool inWorldKeepAliveOnly = false;
    std::chrono::steady_clock::time_point lastKeepAliveSent;
};

uint16_t readU16BE(const uint8_t* p) {
    return static_cast<uint16_t>((static_cast<uint16_t>(p[0]) << 8) | p[1]);
}

void appendU16BE(std::vector<uint8_t>& out, uint16_t v) {
    out.push_back(static_cast<uint8_t>(v >> 8));
    out.push_back(static_cast<uint8_t>(v & 0xFF));
}

void appendU32BE(std::vector<uint8_t>& out, uint32_t v) {
    out.push_back(static_cast<uint8_t>(v >> 24));
    out.push_back(static_cast<uint8_t>((v >> 16) & 0xFF));
    out.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
    out.push_back(static_cast<uint8_t>(v & 0xFF));
}

bool sendAll(int fd, const uint8_t* data, size_t len) {
    size_t off = 0;
    while (off < len) {
        ssize_t n = send(fd, data + off, len - off, MSG_NOSIGNAL);
        if (n == 0) return false;
        if (n < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        off += static_cast<size_t>(n);
    }
    return true;
}

bool sendFrame(int fd, const std::vector<uint8_t>& body) {
    if (body.empty() || body.size() > UINT16_MAX) return false;
    std::vector<uint8_t> frame;
    frame.reserve(2 + body.size());
    appendU16BE(frame, static_cast<uint16_t>(body.size()));
    frame.insert(frame.end(), body.begin(), body.end());
    return sendAll(fd, frame.data(), frame.size());
}

bool isZlibHeader(const std::vector<uint8_t>& d) {
    return d.size() >= 2 && d[0] == 0x78 &&
           (d[1] == 0x01 || d[1] == 0x5E || d[1] == 0x9C || d[1] == 0xDA);
}

std::vector<uint8_t> zlibInflate(const std::vector<uint8_t>& src) {
    z_stream strm{};
    if (inflateInit(&strm) != Z_OK) throw std::runtime_error("inflateInit failed");
    strm.next_in = const_cast<Bytef*>(reinterpret_cast<const Bytef*>(src.data()));
    strm.avail_in = static_cast<uInt>(src.size());

    std::vector<uint8_t> out;
    uint8_t buf[16384];
    int ret = Z_OK;
    while (ret != Z_STREAM_END) {
        strm.next_out = buf;
        strm.avail_out = sizeof(buf);
        ret = inflate(&strm, 0);
        if (ret != Z_OK && ret != Z_STREAM_END) {
            inflateEnd(&strm);
            throw std::runtime_error("zlib inflate failed");
        }
        out.insert(out.end(), buf, buf + (sizeof(buf) - strm.avail_out));
    }
    inflateEnd(&strm);
    return out;
}

std::vector<uint8_t> zlibDeflate(const std::vector<uint8_t>& src, int level = Z_DEFAULT_COMPRESSION) {
    z_stream strm{};
    if (deflateInit(&strm, level) != Z_OK) throw std::runtime_error("deflateInit failed");
    strm.next_in = const_cast<Bytef*>(reinterpret_cast<const Bytef*>(src.data()));
    strm.avail_in = static_cast<uInt>(src.size());

    std::vector<uint8_t> out;
    uint8_t buf[16384];
    int ret = Z_OK;
    do {
        strm.next_out = buf;
        strm.avail_out = sizeof(buf);
        ret = deflate(&strm, Z_FINISH);
        if (ret != Z_OK && ret != Z_STREAM_END) {
            deflateEnd(&strm);
            throw std::runtime_error("zlib deflate failed");
        }
        out.insert(out.end(), buf, buf + (sizeof(buf) - strm.avail_out));
    } while (ret != Z_STREAM_END);
    deflateEnd(&strm);
    return out;
}

std::vector<uint8_t> readFileBytes(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("cannot open msav: " + path);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)),
                                std::istreambuf_iterator<char>());
}

WorldStreamBundle transformMsavToStreamChunks(const std::string& path,
                                              size_t chunkSize,
                                              bool rawMsavPayload) {
    std::vector<uint8_t> msav = readFileBytes(path);
    if (msav.empty()) throw std::runtime_error("msav is empty");

    std::vector<uint8_t> raw = msav;
    if (isZlibHeader(msav)) {
        try {
            raw = zlibInflate(msav);
        } catch (...) {
            raw = msav;
        }
    }

    WorldStreamBundle bundle;
    bundle.uncompressedSize = static_cast<uint32_t>(raw.size());
    bundle.wirePayload = rawMsavPayload ? msav : zlibDeflate(raw);

    uint32_t idx = 0;
    for (size_t off = 0; off < bundle.wirePayload.size(); off += chunkSize) {
        size_t n = std::min(chunkSize, bundle.wirePayload.size() - off);
        StreamChunk ch;
        ch.id = idx++;
        ch.data.assign(bundle.wirePayload.begin() + off,
                       bundle.wirePayload.begin() + off + n);
        bundle.chunks.push_back(std::move(ch));
    }
    return bundle;
}

bool sendRegisterTCP(int fd, uint32_t connId) {
    std::vector<uint8_t> body;
    body.push_back(0x00);
    appendU32BE(body, connId);
    return sendFrame(fd, body);
}

bool sendKeepAlive(int fd, const Options& opt) {
    std::vector<uint8_t> body;
    if (opt.useFeKeepAlive) {
        body.push_back(0xFE);
        body.push_back(opt.keepAliveId);
    } else {
        body.push_back(opt.keepAliveId);
        appendU16BE(body, 0);
        body.push_back(0);
    }
    return sendFrame(fd, body);
}

bool sendWorldToClient(ClientSession& c, const WorldStreamBundle& bundle, const Options& opt) {
    if (opt.worldBeginId >= 0) {
        std::vector<uint8_t> beginPkt;
        beginPkt.push_back(static_cast<uint8_t>(opt.worldBeginId));
        appendU16BE(beginPkt, 0);
        beginPkt.push_back(0);
        if (!sendFrame(c.fd, beginPkt)) return false;
    }

    // StreamBegin: streamId(4) + totalLen(4) + type(1)
    std::vector<uint8_t> beginPayload;
    beginPayload.reserve(9);
    appendU32BE(beginPayload, c.connId);
    appendU32BE(beginPayload, static_cast<uint32_t>(bundle.wirePayload.size()));
    beginPayload.push_back(opt.streamType);

    std::vector<uint8_t> beginBody;
    beginBody.reserve(4 + beginPayload.size());
    beginBody.push_back(opt.streamBeginId);
    appendU16BE(beginBody, static_cast<uint16_t>(beginPayload.size()));
    beginBody.push_back(0);
    beginBody.insert(beginBody.end(), beginPayload.begin(), beginPayload.end());
    if (!sendFrame(c.fd, beginBody)) return false;

    for (const auto& ch : bundle.chunks) {
        std::vector<uint8_t> chunkPayload;
        chunkPayload.reserve(6 + ch.data.size());
        appendU32BE(chunkPayload, c.connId);
        appendU16BE(chunkPayload, static_cast<uint16_t>(ch.data.size()));
        chunkPayload.insert(chunkPayload.end(), ch.data.begin(), ch.data.end());

        std::vector<uint8_t> chunkBody;
        chunkBody.reserve(4 + chunkPayload.size());
        chunkBody.push_back(opt.streamChunkId);
        appendU16BE(chunkBody, static_cast<uint16_t>(chunkPayload.size()));
        chunkBody.push_back(0);
        chunkBody.insert(chunkBody.end(), chunkPayload.begin(), chunkPayload.end());
        if (!sendFrame(c.fd, chunkBody)) return false;
    }

    c.worldSent = true;
    c.inWorldKeepAliveOnly = true;
    c.lastKeepAliveSent = std::chrono::steady_clock::now();
    std::cout << "[WORLD] conn=" << c.connId << " sent " << bundle.chunks.size()
              << " StreamChunks (" << bundle.wirePayload.size() << "B) -> keepAlive-only mode\n";
    return true;
}

std::vector<uint8_t> buildDiscoveryReply(uint32_t players) {
    auto putStr = [](std::vector<uint8_t>& b, const std::string& s) {
        uint8_t len = static_cast<uint8_t>(std::min<size_t>(s.size(), 255));
        b.push_back(len);
        b.insert(b.end(), s.begin(), s.begin() + len);
    };
    std::vector<uint8_t> p;
    putStr(p, "MockV160World");
    putStr(p, "msav-world");
    appendU32BE(p, players);
    appendU32BE(p, 1);
    appendU32BE(p, 160);
    putStr(p, "official");
    p.push_back(0);
    appendU32BE(p, 32);
    putStr(p, "keepAlive only after world");
    putStr(p, "");
    return p;
}

bool parseArgs(int argc, char** argv, Options& opt) {
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--port" && i + 1 < argc) opt.port = static_cast<uint16_t>(std::stoi(argv[++i]));
        else if (a == "--bind" && i + 1 < argc) opt.bindIp = argv[++i];
        else if (a == "--msav" && i + 1 < argc) opt.msavPath = argv[++i];
        else if (a == "--chunk-size" && i + 1 < argc) opt.chunkSize = std::max<size_t>(64, std::stoull(argv[++i]));
        else if (a == "--stream-begin-id" && i + 1 < argc) opt.streamBeginId = static_cast<uint8_t>(std::stoi(argv[++i]));
        else if (a == "--stream-chunk-id" && i + 1 < argc) opt.streamChunkId = static_cast<uint8_t>(std::stoi(argv[++i]));
        else if (a == "--stream-type" && i + 1 < argc) opt.streamType = static_cast<uint8_t>(std::stoi(argv[++i]));
        else if (a == "--world-begin-id" && i + 1 < argc) opt.worldBeginId = std::stoi(argv[++i]);
        else if (a == "--keepalive-id" && i + 1 < argc) opt.keepAliveId = static_cast<uint8_t>(std::stoi(argv[++i]));
        else if (a == "--keepalive-interval" && i + 1 < argc) opt.keepAliveIntervalSec = std::max(1, std::stoi(argv[++i]));
        else if (a == "--raw-msav") opt.rawMsavPayload = true;
        else if (a == "--no-fe-keepalive") opt.useFeKeepAlive = false;
        else return false;
    }
    return !opt.msavPath.empty();
}

} // namespace

int main(int argc, char** argv) {
    std::signal(SIGPIPE, SIG_IGN);
    std::signal(SIGINT, onSignal);

    Options opt;
    if (!parseArgs(argc, argv, opt)) {
        std::cerr << "Usage: " << argv[0] << " --msav <path.msav> [--port 6571] [--chunk-size 1024]"
                  << " [--stream-begin-id 0] [--stream-chunk-id 1] [--stream-type 2]"
                  << " [--world-begin-id N] [--keepalive-id 2] [--keepalive-interval 5] [--raw-msav]\n";
        return 2;
    }

    WorldStreamBundle bundle;
    try {
        bundle = transformMsavToStreamChunks(opt.msavPath, opt.chunkSize, opt.rawMsavPayload);
    } catch (const std::exception& e) {
        std::cerr << "MSAV transform error: " << e.what() << '\n';
        return 1;
    }

    std::cout << "[MSAV] raw=" << bundle.uncompressedSize << "B wire=" << bundle.wirePayload.size()
              << "B chunks=" << bundle.chunks.size() << '\n';

    int tcpListen = socket(AF_INET, SOCK_STREAM, 0);
    int udpSock = socket(AF_INET, SOCK_DGRAM, 0);
    int reuse = 1;
    setsockopt(tcpListen, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
    setsockopt(udpSock, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(opt.port);
    inet_pton(AF_INET, opt.bindIp.c_str(), &addr.sin_addr);

    if (bind(tcpListen, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0 ||
        listen(tcpListen, 32) < 0 ||
        bind(udpSock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
        std::perror("bind/listen");
        return 1;
    }

    std::cout << "[*] Listening on " << opt.bindIp << ":" << opt.port << " (TCP+UDP)\n";

    uint32_t nextConnId = 1;
    std::map<int, ClientSession> clients;

    while (gRunning) {
        fd_set rfds;
        FD_ZERO(&rfds);
        FD_SET(tcpListen, &rfds);
        FD_SET(udpSock, &rfds);
        int maxFd = std::max(tcpListen, udpSock);
        for (const auto& [fd, _] : clients) {
            FD_SET(fd, &rfds);
            if (fd > maxFd) maxFd = fd;
        }

        timeval tv{0, 250000};
        int ready = select(maxFd + 1, &rfds, nullptr, nullptr, &tv);
        if (ready < 0) {
            if (errno == EINTR) continue;
            break;
        }

        if (ready > 0 && FD_ISSET(udpSock, &rfds)) {
            uint8_t buf[2048];
            sockaddr_in peer{};
            socklen_t len = sizeof(peer);
            ssize_t n = recvfrom(udpSock, buf, sizeof(buf), 0,
                                 reinterpret_cast<sockaddr*>(&peer), &len);
            if (n >= 2 && buf[0] == 0xFE && buf[1] == 0x01) {
                auto reply = buildDiscoveryReply(static_cast<uint32_t>(clients.size()));
                sendto(udpSock, reply.data(), reply.size(), 0,
                       reinterpret_cast<sockaddr*>(&peer), len);
            } else if (n > 0) {
                sendto(udpSock, buf, static_cast<size_t>(n), 0,
                       reinterpret_cast<sockaddr*>(&peer), len);
            }
        }

        if (ready > 0 && FD_ISSET(tcpListen, &rfds)) {
            sockaddr_in peer{};
            socklen_t len = sizeof(peer);
            int cfd = accept(tcpListen, reinterpret_cast<sockaddr*>(&peer), &len);
            if (cfd >= 0) {
                ClientSession c;
                c.fd = cfd;
                c.connId = nextConnId++;
                c.registered = sendRegisterTCP(cfd, c.connId);
                c.lastKeepAliveSent = std::chrono::steady_clock::now();
                std::cout << "[TCP] accept conn=" << c.connId << " reg=" << c.registered << '\n';
                clients.emplace(cfd, std::move(c));
            }
        }

        auto now = std::chrono::steady_clock::now();
        for (auto it = clients.begin(); it != clients.end();) {
            ClientSession& c = it->second;
            bool drop = false;

            if (ready > 0 && FD_ISSET(c.fd, &rfds)) {
                uint8_t tmp[4096];
                ssize_t n = recv(c.fd, tmp, sizeof(tmp), 0);
                if (n <= 0) {
                    drop = true;
                } else {
                    c.rx.insert(c.rx.end(), tmp, tmp + n);
                    while (c.rx.size() >= 2) {
                        uint16_t flen = readU16BE(c.rx.data());
                        if (flen == 0 || c.rx.size() < 2u + flen) break;
                        const uint8_t* body = c.rx.data() + 2;

                        bool isKeepAlive = (flen >= 2 && body[0] == 0xFE && body[1] == opt.keepAliveId) ||
                                           (body[0] == opt.keepAliveId);

                        if (isKeepAlive) {
                            sendKeepAlive(c.fd, opt);
                            c.lastKeepAliveSent = now;
                        } else if (!c.worldSent) {
                            // Любой первый прикладной пакет (например ConnectPacket) триггерит отправку мира
                            if (!sendWorldToClient(c, bundle, opt)) {
                                drop = true;
                                break;
                            }
                        } else if (c.inWorldKeepAliveOnly) {
                            // После входа в мир прикладные действия клиента игнорируются
                            sendKeepAlive(c.fd, opt);
                        }
                        c.rx.erase(c.rx.begin(), c.rx.begin() + 2u + flen);
                    }
                }
            }

            if (!drop && c.inWorldKeepAliveOnly) {
                auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(now - c.lastKeepAliveSent).count();
                if (elapsed >= opt.keepAliveIntervalSec) {
                    if (!sendKeepAlive(c.fd, opt)) drop = true;
                    else c.lastKeepAliveSent = now;
                }
            }

            if (drop) {
                std::cout << "[TCP] close conn=" << c.connId << '\n';
                close(c.fd);
                it = clients.erase(it);
            } else {
                ++it;
            }
        }
    }

    for (auto& [fd, _] : clients) close(fd);
    close(udpSock);
    close(tcpListen);
    return 0;
}