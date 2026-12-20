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
      //writeInPacket->ui8(2);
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
      writeInPacket->i16(htons(16));
      writeInPacket->str("kaGRwxpQOnwAAAAAMFmeFA==");
      writeInPacket->ui8(1);
      writeInPacket->i16(htons(8));
      writeInPacket->str("4b51OX5Bh9E=");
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
static net::Client Client;
static int idStream = 0; static int totalStream = 0;
static uint8_t typeStream = 0; static bool isStreaming = false; static bool isEndStreaming = false;
void addListenerForPackets() {
    arc::Events::on([](arc::Events::Event wwwq){
        int idw = 0; int offset = 0;
        memcpy(&idw, wwwq.data.items + offset, 4); offset += 4;
        memcpy(&totalStream, wwwq.data.items + offset, 4); offset += 4;
        memcpy(&typeStream, wwwq.data.items + offset, 1); offset += 1;
        idw = htonl(idw);
        totalStream = htonl(totalStream);
        isStreaming = true;
        isEndStreaming = false;
   }, "0Packet");
    arc::Events::on([](arc::Events::Event www){
       int id = 0; int offset = 0;

        memcpy(&id, www.data.items + offset, 4); offset += 4;
        if(!isStreaming) {
            arc::Events::fire("WorldStreamEndPacket");
        }
        }, "2Packet");
    arc::Events::on([](arc::Events::Event wwwq){
        int idw = 0; int offset = 0;
        memcpy(&idw, wwwq.data.items + offset, 4); offset += 4;
        idw = htonl(idw);
        if(idw == totalStream) {
            isEndStreaming = true;
        }
    }, "1Packet");
    arc::Events::on([](arc::Events::Event wwwq){
        arc::Events::fire("ConnectionPacket", wwwq);
    }, "3Packet");
    arc::Events::on([](arc::Events::Event wwwq){
        arc::Events::fire("0Packet", wwwq);
    }, "ConnectionPacket");
    arc::Events::on([](arc::Events::Event wwwq){
         Client.send(net::Packet{31}, true);
    }, "WorldStreamEndPacket");
}

int main() {
    arc::util::Log::log("Тестовый клиент запустился.");
    ConnetPacket packet; packet.init();
    addListenerForPackets();
    Client.targetIp = "127.0.0.1"; Client.targetPort = 6571;
    Client.init(); Client.connect();
    Client.send(
            net::Packet{
                    3,
                    93,
                    arc::structures::Seq<uint8_t>(packet.buffer, packet.writeInPacket->getOffset())
            },
            true
    );

    while(true) {
        arc::Core::executeListener();

        usleep(100);
    }
    /*arc::util::Log::log("Объект Client успешно соединился с сервером.");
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
    return 0; */
}

