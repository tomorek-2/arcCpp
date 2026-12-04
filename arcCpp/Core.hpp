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
}