#pragma once

#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <stdexcept>
#include <functional>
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
        void send(Packet packet) {
            char bufferStack[1024];
            char* ptrBuffer = bufferStack;
            if(socketNum != -1 && socketNum != 0) {
                if(((packet.length & 0x80) != 0) && (((uint16_t) packet.length + (uint16_t) packet.length2) > sizeof(bufferStack))) {
                        ptrBuffer = new char[((uint16_t)packet.length + (uint16_t)packet.length2)];


                }
                int size = 0;
                memcpy(ptrBuffer + size, &packet.type, sizeof(packet.type)); size += sizeof(packet.type);
                memcpy(ptrBuffer + size, &packet.length, sizeof(packet.length)); size += sizeof(packet.length);
                if((packet.length & 0x80) != 0) {
                    memcpy(ptrBuffer + size, &packet.length2, sizeof(packet.length2)); size += sizeof(packet.length2);
                }
                memcpy(ptrBuffer + size, packet.data.items, packet.data.totalSpace); size += packet.data.totalSpace;
                ::send(socketNum, ptrBuffer, size, 0);
                if (ptrBuffer != bufferStack) {
                    delete[] ptrBuffer; // Память из кучи очищена!
                }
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

