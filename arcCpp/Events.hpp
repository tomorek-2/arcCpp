#ifndef ARC_EVENTS_HPP
#define ARC_EVENTS_HPP
#include <functional>
#include <string>
#include "arcCpp/struct/ObjectMap.hpp"
#include "arcCpp/struct/Seq.hpp"
#include "cstdint"
namespace arc {
    class Events {

    public:
        struct Event{
            u_int16_t type = 0;
            int size = 0;
            arc::structures::Seq<uint8_t> data;
            bool isEmpty = true;
            Event(const Event& other) {
                type = other.type;
                size = other.size;
                data = other.data;
                isEmpty = other.isEmpty;

            }

            Event() = default;
            Event(u_int16_t type, int size) {
                this->type = type;
                this->size = size;
            }
        };
      static  void on(const std::function<void()>& callbackF, std::string);
        static  void on(const std::function<void(const Event&)>& callbackF, std::string);
      static  arc::structures::ObjectMap<std::string, arc::structures::Seq<std::function<void(const Event&)>>*> eventsMa;
        static void fire(std::string name);
        static void fire(std::string name, const Event &event);
static void remove(std::string name);
static void clear();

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

