#include "Events.hpp"
#include "map"
#include <functional>
#include <string>
#include "arcCpp/struct/Seq.hpp"
#include "arcCpp/struct/ObjectMap.hpp"
//Я не могу написать Seq, ObjectMap в один день с событиями.
namespace arc {
    /*  struct Events::Event {
        u_int16_t type = 0;
        int size = 0;
        arc::structures::Seq<uint8_t> data;
        bool isEmpty = true;
    };  */
 arc::structures::ObjectMap<std::string, arc::structures::Seq<std::function<void(const Events::Event&)>>*> Events::eventsMa;


    void Events::on(const std::function<void( const Events::Event&)>& callbackF, std::string name) {

        if(!eventsMa.contains(name)) {
            auto* seq = new arc::structures::Seq<std::function<void(const Event&)>>(7, callbackF);
            eventsMa.put(name, seq);
            return;
        }
        auto* seq = eventsMa.get(name);
        seq->add(callbackF);
        return;

    };
void Events::fire(std::string name) {


if(!eventsMa.contains(name)) {
    return;
}

auto* seq = eventsMa.get(name);
for(int i = 0; i < seq->totalSpace; i++) {
    seq->items[i](Event{});
}

};
    void Events::fire(std::string name, const Event &event) {


        if(!eventsMa.contains(name)) {
            return;
        }

        auto* seq = eventsMa.get(name);
        for(int i = 0; i < seq->totalSpace; i++) {
            seq->items[i](event);
        }

    };

void Events::remove(std::string name) {
delete eventsMa.get(name);
eventsMa.remove(name);


};
void Events::clear() {
    eventsMa.clear();


}

}






