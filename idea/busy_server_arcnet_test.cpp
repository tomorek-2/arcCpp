// ArcNet Тестовый TCP-Сервер для тестирования MindustryClient.cpp
#include <iostream>
#include <string>
#include <cstring>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include "arcCpp/util/Log.hpp"

int main() {
    int port = 6571;
    int serverFd = socket(AF_INET, SOCK_STREAM, 0);
    if (serverFd < 0) {
        arc::util::Log::err("Ошибка создания сокета сервера!");
        return 1;
    }

    int opt = 1;
    setsockopt(serverFd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;
    address.sin_port = htons(port);

    if (bind(serverFd, (struct sockaddr*)&address, sizeof(address)) < 0) {
        arc::util::Log::err("Ошибка bind на порт " + std::to_string(port));
        close(serverFd);
        return 1;
    }

    if (listen(serverFd, 5) < 0) {
        arc::util::Log::err("Ошибка listen!");
        close(serverFd);
        return 1;
    }

    arc::util::Log::info("<Тестовый ArcNet/Mindustry Сервер запущен на порту " + std::to_string(port) + ">");

    while (true) {
        sockaddr_in clientAddr{};
        socklen_t addrLen = sizeof(clientAddr);
        int clientFd = accept(serverFd, (struct sockaddr*)&clientAddr, &addrLen);

        if (clientFd < 0) {
            arc::util::Log::err("Ошибка accept клиента!");
            continue;
        }

        char clientIp[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &clientAddr.sin_addr, clientIp, INET_ADDRSTRLEN);
        arc::util::Log::info("Клиент подключился с IP: " + std::string(clientIp));

        // 1. АВТОМАТИЧЕСКАЯ РЕГИСТРАЦИЯ TCP: Сервер СРАЗУ отправляет RegisterTCP при подключении!
        // Кадр RegisterTCP: [2B Big-Endian Length = 5] + [1B Type = 1 (RegisterTCP)] + [4B ConnID = 101]
        uint8_t regTcpPacket[7] = {0};
        uint16_t regLen = htons(5);
        uint8_t regType = 1; // FrameworkMessage.RegisterTCP
        uint32_t connId = htonl(101);

        std::memcpy(regTcpPacket, &regLen, 2);
        regTcpPacket[2] = regType;
        std::memcpy(regTcpPacket + 3, &connId, 4);

        send(clientFd, regTcpPacket, 7, 0);
        arc::util::Log::info("<-- Сервер автоматически отправляет RegisterTCP (ConnID = 101) при подключении!");

        uint8_t buffer[4096] = {0};

        while (true) {
            ssize_t bytesRead = recv(clientFd, buffer, sizeof(buffer), 0);
            if (bytesRead <= 0) {
                arc::util::Log::info("Клиент отключился.");
                break;
            }

            arc::util::Log::info("Получено сырых байт из сокета: " + std::to_string(bytesRead));

            if (bytesRead < 3) {
                arc::util::Log::err("Слишком мало байт для заголовка ArcNet кадра!");
                continue;
            }

            // 1. Читаем 2 байта длины (Big-Endian):
            uint16_t rawLen = 0;
            std::memcpy(&rawLen, buffer, 2);
            uint16_t payloadLength = ntohs(rawLen);

            // 2. Читаем 1 байт типа пакета:
            uint8_t packetType = buffer[2];
            if (packetType == 0) {
                continue;
            }
            arc::util::Log::info("--> Пакет распарсен:");
            arc::util::Log::info("    - Заявленная длина полезной нагрузки: " + std::to_string(payloadLength) + " байт");
            arc::util::Log::info("    - Тип пакета (Packet Type): " + std::to_string((int)packetType));

            // Проверяем, сколько байт полезной нагрузки реально пришло:
            ssize_t actualPayload = bytesRead - 3;
            arc::util::Log::info("    - Полезная нагрузка (фактически пришло): " + std::to_string(actualPayload) + " байт");

            if (actualPayload > 0) {
                // Извлекаем ID пакета внутри полезной нагрузки (1-й байт):
                uint8_t innerPacketId = buffer[3];
                arc::util::Log::info("    - ID пакета внутри полезной нагрузки (ConnectPacket ID): " + std::to_string((int)innerPacketId));

                // Если это ConnectPacket (ID 2):
                if (innerPacketId == 2 && actualPayload >= 5) {
                    uint32_t rawVer = 0;
                    std::memcpy(&rawVer, buffer + 4, 4);
                    uint32_t version = ntohl(rawVer);
                    arc::util::Log::info("    - Версия клиента Mindustry: " + std::to_string(version));
                }
            }

            // 3. Отправляем ответный тестовый пакет клиенту (например, тип=1, длина=4):
            // Кадр: [2B Big-Endian Length = 5] + [1B Type = 1] + [4B Data = Connection ID 101]
            uint8_t response[8] = {0};
            uint16_t respLen = htons(5);
            uint8_t respType = 1; // Ответный пакет типа 1
            uint32_t connId = htonl(101);

            std::memcpy(response, &respLen, 2);
            response[2] = respType;
            std::memcpy(response + 3, &connId, 4);

            send(clientFd, response, 7, 0);
            arc::util::Log::info("<-- Сервер отправил ответный пакет (Type=1, ConnID=101) клиенту!");
        }

        close(clientFd);
        arc::util::Log::info("Соединение с клиентом закрыто. Ожидание следующего подключения...");
    }

    close(serverFd);
    return 0;
}

