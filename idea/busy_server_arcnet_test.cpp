//Вайбкод ArcNet Тестовый Сервер
#include <iostream>
#include <string>
#include <cstring>
#include <charconv>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include "arcCpp/util/Log.hpp"

// ArcNet Тестовый TCP-Сервер
int main() {
    int port = 6560;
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

    arc::util::Log::info("<ArcNet Сервер запущен на порту " + std::to_string(port) + ">");

    while (true) {
        sockaddr_in clientAddr{};
        socklen_t addrLen = sizeof(clientAddr);
        int clientFd = accept(serverFd, (struct sockaddr*)&clientAddr, &addrLen);

        if (clientFd < 0) {
            arc::util::Log::err("Ошибка accept клиента!");
            continue;
        }

        arc::util::Log::info("Клиент MlogI подключился к ArcNet серверу!");

        uint8_t buffer[1024] = {0};
        ssize_t bytesRead = recv(clientFd, buffer, sizeof(buffer), 0);

        if (bytesRead > 0) {
            // 1. Парсим заголовок ArcNet кадра:
            uint8_t packetType = buffer[0];
            uint16_t payloadLength = 0;
            int headerSize = 2;

            if ((buffer[1] & 0x80) != 0) {
                headerSize = 3;
                payloadLength = (buffer[1] & 0x7F) | (static_cast<uint16_t>(buffer[2]) << 7);
            } else {
                payloadLength = buffer[1];
            }

            // 2. Извлекаем строку из полезных данных ArcNet кадра:
            std::string receivedStr(reinterpret_cast<char*>(buffer + headerSize), payloadLength);
            arc::util::Log::info("ArcNet Сервер получил запрос: [" + receivedStr + "]");

            // 3. Конвертируем строку в double через std::from_chars:
            double number = 0.0;
            auto [ptr, ec] = std::from_chars(receivedStr.data(), receivedStr.data() + receivedStr.size(), number);

            if (ec != std::errc{}) {
                number = 0.0; // Если строка не содержала число
            }

            arc::util::Log::info("Распарсено double число: " + std::to_string(number));

            // 4. Формируем бинарный ответ в формате ArcNet:
            // [1B: Type=1] + [1B: VarInt Length=8] + [8B: double number]
            uint8_t responsePacket[10] = {0};
            responsePacket[0] = 1; // ArcNet Framework Data Packet ID
            responsePacket[1] = 8; // Длина 8 байт (размер double)

            // Копируем сырые 8 байт числа double прямо в пакет:
            std::memcpy(responsePacket + 2, &number, sizeof(double));

            // 5. Отправляем бинарный ArcNet пакет клиенту MlogI:
            send(clientFd, responsePacket, sizeof(responsePacket), 0);
            arc::util::Log::info("ArcNet Сервер отправил 10 бинарных байт (double = " + std::to_string(number) + ")");
        }

        close(clientFd);
        arc::util::Log::info("Клиент отключен. Ожидание следующего подключения...");
    }

    close(serverFd);
    return 0;
}
