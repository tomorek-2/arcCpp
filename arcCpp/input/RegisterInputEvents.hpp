//Я брошу пока этот файл.
#include <atomic>
#include <cstdint>
#include <cstring>
namespace arc::input {
    class RegisterInputEvents {
      struct keyState {
          bool isBusy = true;
          char state = 0;
          uint8_t status = 0;
      };
        keyState *lastUpdate;
        std::atomic<int> lastUpdateSize;
        keyState *thisUpdate;
        std::atomic<int> thisUpdateSize;
        void init() {
            if(lastUpdate == nullptr)
            lastUpdate = new keyState[512];
            if(thisUpdate == nullptr)
            thisUpdate = new keyState[512];

        }
        void updateState(char* inputC, int size) { //Массив из 512 элементов.
            if (lastUpdate == nullptr) init();

            if (inputC != nullptr) {
                for (int i = 0; i < size; i++) {
                    char c = inputC[i];
                    switch (c) {
                        case 'a': {
                            uint8_t status = 1;
                            if (lastUpdate[static_cast<int>('a')].status == 1 ||
                                lastUpdate[static_cast<int>('a')].status == 2) {
                                status = 2;
                            }
                            thisUpdate[static_cast<int>('a')] = keyState{false,
                                                                         static_cast<int>('a'),
                                                                         status};
                            break;
                        }

                    }

                }
                std::memcpy(lastUpdate, thisUpdate, sizeof(*lastUpdate) * 512);
            }
        }
       };
}
