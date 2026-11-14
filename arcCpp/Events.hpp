#ifndef ARC_EVENTS_HPP
#define ARC_EVENTS_HPP
#include <functional>
#include <string>
#include "arcCpp/struct/ObjectMap.hpp"
#include "arcCpp/struct/Seq.hpp"
namespace arc {
    class Events {

    public:
      static  void on(const std::function<void()>& callbackF, std::string);
      static  arc::structures::ObjectMap<std::string, arc::structures::Seq<std::function<void()>>*> eventsMa;
        static void fire(std::string name);
static void remove(std::string name);
static void clear();
struct Event{
    u_int16_t type = 0;
    u_int8_t* data = nullptr;

};
        struct NetEvent{
            u_int16_t type = 0;
            u_int8_t packetType = 0;
            u_int16_t packetLength = 0;
            u_int8_t* data = nullptr;

        };
    private:

        Events() = delete;
        ~Events() = delete;

    };
}


#endif

