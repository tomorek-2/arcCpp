#pragma once
#include <atomic>
#include "arcCpp/struct/Seq.hpp"
#include <functional>
#include <mutex>
namespace arc::Core {
    inline std::atomic<bool> AreHaveListener = false;
    inline arc::structures::Seq<std::function<void()>> Listener; //Я ошибся с названием, как нибудь исправлю
    inline std::mutex listenerMutex;
    inline void addListener(std::function<void()> listener) {
        listenerMutex.lock();
        Listener.add(listener);
        listenerMutex.unlock();
    }
    inline void executeListener(){
        listenerMutex.lock();
        for(int i = 0; i < Listener.totalSpace; i++) {
         try {
             if(i < Listener.length)
             Listener.items[i]();
         } catch(...) {


         }
        }
        listenerMutex.unlock();
    }
    static void writeInBufferInt32(uint8_t* buffer, int32_t value, int offset) {
        buffer[offset] = static_cast<uint8_t>((value >> 24) & 0xFF);
        buffer[offset + 1] = static_cast<uint8_t>((value >> 16) & 0xFF);
        buffer[offset + 2] = static_cast<uint8_t>((value >> 8) & 0xFF);
        buffer[offset + 3] = static_cast<uint8_t>(value & 0xFF);
    }
}