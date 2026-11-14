#pragma once

#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <stdexcept>
#include <functional>
#include <thread>
namespace arc::posix::net {
    class Client {

    public:
        int socketNum = 0;
        int targetPort = 0;
        sockaddr_in targetAddr{};
        std::string targetIp =  "127.0.0.1";
        uint8_t buffer[4096];
        Client() {


        }
        void init() {
            socketNum = socket(AF_INET, SOCK_STREAM, 0);
            if(socketNum == -1) {
               throw std::runtime_error("Ошибка создания сокета");
                return;
            }
        }

         void connect(bool isIPv4) {
             targetAddr.sin_family = isIPv4 ? AF_INET : AF_INET6;
             targetAddr.sin_port = htons(targetPort);

             inet_pton(AF_INET, targetIp.c_str(), &targetAddr.sin_addr);
          int status = ::connect(socketNum, (struct sockaddr*)&targetAddr, sizeof(targetAddr));
          if(status == -1) throw std::runtime_error("Ошибка подключения к серверу: " + std::to_string(errno));

         }
        void send(const uint8_t* data, int size) {
            if(socketNum != -1 && socketNum != 0) {
                ::send(socketNum, data, size, 0);

            }
        }

        void read(std::function<void(uint8_t*, int)> callback) {

            if(socketNum != -1 && socketNum != 0) {
                int status =  ::recv(socketNum, buffer, sizeof(buffer), 0);
                callback(buffer, status);
            }
        }
        void disconnect() {
            if (socketNum > 0) {
                ::shutdown(socketNum, SHUT_RDWR);

                ::close(socketNum);

                socketNum = 0;
            }
        }
        ~Client() {
            disconnect();
        }
    };
}
#include "arcCpp/struct/Seq.hpp"
#include "arcCpp/util/io/Writes.hpp"
#include <poll.h>
#include "atomic"
namespace arc::net {
    struct Packet {
        uint8_t type = 0;
        uint8_t length = 0;
        uint8_t length2 = 0;
        arc::structures::Seq<uint8_t> data{25};

    };
    class Client {
    public:
        int socketNum = 0;
        int targetPort = 0;
        sockaddr_in targetAddr{};
        std::string targetIp =  "127.0.0.1";
        uint8_t buffer[4096];
        std::atomic<bool> isStub = false;
        Client() {


        }
        void init() {
            socketNum = socket(AF_INET, SOCK_STREAM, 0);
            if(socketNum == -1) {
                throw std::runtime_error("Ошибка создания сокета");
                return;
            }
            std::thread thread([this](){
                pollfd pfd;
                pfd.fd = socketNum;
                pfd.events = POLLIN;
                while(true) {
                    int ret = poll(&pfd, 1, 100);
                    if(ret > 0 && (pfd.revents & POLLIN)) {
                        int recvsBytes = ::recv(socketNum, buffer, sizeof(buffer), 0);
                        if(recvsBytes > 0) {
                            auto packetWWW = this->readArcNetPacket(buffer, recvsBytes);
                            if(isStub == true) {
                                isStub = false;
                                continue;
                            }
                            if (packetWWW.type == 0) {
                                send(Packet{0, 0}, false);
                            }
                        } else if(recvsBytes == 0 || recvsBytes == -1) {
                            break;
                        }
                    }
                }
            });
            thread.detach();
        }

        void connect() {
            targetAddr.sin_family = AF_INET;
            targetAddr.sin_port = htons(targetPort);

            inet_pton(AF_INET, targetIp.c_str(), &targetAddr.sin_addr);
            int status = ::connect(socketNum, (struct sockaddr*)&targetAddr, sizeof(targetAddr));
            if(status == -1) throw std::runtime_error("Ошибка подключения к серверу: " + std::to_string(errno));

        }
        void send(Packet packet, bool sendData) {
            char bufferStack[1024];
            char* ptrBuffer = bufferStack;
            if(socketNum != -1 && socketNum != 0) {
                if(((packet.length & 0x80) != 0) && (((uint16_t)((packet.length & 0x80) | (packet.length2 << 7))) > sizeof(bufferStack))) {
                        ptrBuffer = new char[ 3 + ((uint16_t)((packet.length & 0x7F) | (packet.length2 << 7)))];


                }
                int size = 0;
                memcpy(ptrBuffer + size, &packet.type, sizeof(packet.type)); size += sizeof(packet.type);
                memcpy(ptrBuffer + size, &packet.length, sizeof(packet.length)); size += sizeof(packet.length);
                if((packet.length & 0x80) != 0) {
                    memcpy(ptrBuffer + size, &packet.length2, sizeof(packet.length2)); size += sizeof(packet.length2);
                }
                if(sendData) {
                    memcpy(ptrBuffer + size, packet.data.items, packet.data.totalSpace);
                    size += packet.data.totalSpace;
                }
                ::send(socketNum, ptrBuffer, size, 0);
                if (ptrBuffer != bufferStack) {
                    delete[] ptrBuffer;
                }

            }
        }

        Packet read() {
            int recvsBytes = ::read(socketNum, buffer, sizeof(buffer));
            return readArcNetPacket(buffer, recvsBytes);
        }
        Packet readArcNetPacket(uint8_t* ptrBuffer, int recvBytes) {
            if(ptrBuffer == nullptr || recvBytes < 2) {
                isStub = true;
                return Packet{};
            }
            uint8_t offset = 2;
            uint16_t type = 0;
            uint16_t length = 0;
            type = (uint16_t)(ptrBuffer[0]);
            Packet packet{(uint8_t)type};
            if(((ptrBuffer[1] & 0x80) != 0) && (((uint16_t)((ptrBuffer[1] & 0x80) | (ptrBuffer[2] << 7))) > 0)) {
                 length = ((uint16_t)((ptrBuffer[1] & 0x7F) | (ptrBuffer[2] << 7)));
                packet.length = (uint8_t)(ptrBuffer[1] & 0x7F);
                packet.length2 = (uint8_t)(ptrBuffer[2]);
                offset = 3;
            } else {
                packet.length = (uint8_t)(ptrBuffer[1]);
                length = (uint16_t)(ptrBuffer[1]);
            }
            if(packet.data.length <= length) {
                packet.data.createArray(length + 1);

            }
            if(length <= recvBytes - offset)
            memcpy(packet.data.items, ptrBuffer + offset, length);
            packet.data.totalSpace = length;
            return packet;
        }
        void disconnect() {
            if (socketNum > 0) {
                ::shutdown(socketNum, SHUT_RDWR);

                ::close(socketNum);

                socketNum = 0;
            }
        }
        ~Client() {
            disconnect();
        }
    };
}

