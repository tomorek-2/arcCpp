#include "arcCpp/net/Client.hpp"
#include "arcCpp/util/Log.hpp"
#include <unistd.h>
#include <sys/socket.h>
#include "arpa/inet.h"
#include <thread>
#include <functional>
#include <zlib.h>
namespace net = arc::net;
struct ConnetPacket {
    uint8_t buffer[4096];
    arc::util::io::Writes* writeInPacket;
  void init() {
      writeInPacket = new arc::util::io::Writes(buffer, 4096);
      writeInPacket->ui8(2);
      writeInPacket->i(htonl(160));
      writeInPacket->ui8(1);
      writeInPacket->i16(htons(8));
      writeInPacket->str("official");
      writeInPacket->ui8(1);
      writeInPacket->i16(htons(10));
      writeInPacket->str("arcCppTest");
      writeInPacket->ui8(1);
      writeInPacket->i16(htons(2));
      writeInPacket->str("en");
      writeInPacket->ui8(1);
      writeInPacket->str("kaGRwxpQOnwAAAAAMFmeFA==");
      //writeInPacket->str("����▒P:|0Y�");
      const char* uuidBytes = "▒P:|0Y";
      uint32_t crcVal = crc32(0L, reinterpret_cast<const Bytef*>(uuidBytes), sizeof("▒P:|0Y") - 1);

      writeInPacket->l(htobe64(static_cast<long>(crcVal)));
      writeInPacket->ui8(0);
      writeInPacket->i(htonl(17548942));
      writeInPacket->ui8(0);
      memcpy(buffer, writeInPacket->toBytes(), writeInPacket->getOffset());
  }
    ~ConnetPacket() {
        delete writeInPacket;
    }
};
net::Packet createWorldLoadedPacket() {
    uint8_t buffer[16] = {0};
    arc::util::io::Writes writer(buffer, sizeof(buffer));

    writer.ui8(1);
    writer.ui8(28);

    net::Packet pkt;
    pkt.type = 1;
    pkt.length = static_cast<uint8_t>(writer.getOffset());
    pkt.data = std::move(arc::structures::Seq<uint8_t>(writer.toBytes(), writer.getOffset()));
    return pkt;

}
int main() {

    arc::util::Log::log("Клиент стартовал.");
    ConnetPacket packetConnect;
    arc::util::Log::log("Иницилизация пакета соединения");
    packetConnect.init();
    net::Client Client;
    Client.targetIp = "127.0.0.1"; Client.targetPort = 6571;
    Client.init(); Client.connect();
    char[100] tmpNuffer;
    ::send(Client.socketNum, );
    arc::util::Log::log("Объект Client успешно соединился с сервером.");
    Client.send(net::Packet{3, static_cast<uint16_t>(packetConnect.writeInPacket->getOffset()), arc::structures::Seq<uint8_t>(&packetConnect.buffer, packetConnect.writeInPacket->getOffset())},
                true);
    arc::util::Log::log("Этап отправки пакета, который означает завершение загрузку карты");
    Client.send(createWorldLoadedPacket(), true);
    while (true) {
        if(Client.socketNum <= -1 || Client.socketNum == 0) break;
        sleep(1);
    }
    arc::util::Log::log("Код почти завершился.");

    usleep(10000);
    arc::util::Log::log("Код завершился без ошибок, все дальнейшие ошибки будут из-за говнокода");
    return 0;
}

