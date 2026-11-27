#ifndef ARC_STRUCTURE_SEQ_HPP
#define ARC_STRUCTURE_SEQ_HPP
#include <string>
#include <stdexcept>
#include <cstring>
namespace arc::structures {

    template <typename T>
    class Seq {
    public:
        int length = 500;

        T* items = nullptr;
        bool* freeSpace = nullptr;
        int freeSpaceI = 0;
        int totalSpace = 0;
        bool contains(T itemC) {
            if(items == nullptr) createArray(length);
            for(int i = 0; i < length; i++) {
                if(itemC == items[i]) return true;
            }
            return false;


        };

        Seq() {
            if(items == nullptr) {
                createArray(length);
            }

        };
        Seq(int size) {
            if(items == nullptr) {
                if (size > 5) {
                    length = size;
                    createArray(length);
                } else throw std::invalid_argument("Передано в конструктор seq размер меньше 5");
            }
        };
        Seq(void* data, ssize_t sizeData) {
            if(items == nullptr) {
                createArray(length + sizeData);
               if(length <= (totalSpace + sizeData)) {
                   length = (sizeData > 5) ? static_cast<int>(sizeData) : 500;
                   createArray(length + sizeData + totalSpace);
                   std::memcpy(this->items + totalSpace, data, sizeData);
                   totalSpace += sizeData;
               } else {
                   std::memcpy(this->items + totalSpace, data, sizeData);
                   totalSpace += sizeData;
               }
            }
        };
        Seq(int size, T item) {
            if(items == nullptr) {
                if (size > 5) {
                    length = size;
                    createArray(length);
                   add(item);
                } else throw std::invalid_argument("Передано в конструктор seq размер меньше 5");
            }
        };
        void add(T item)  {
            totalSpace++;
            if(items == nullptr) createArray(length);
            while(true) {
                if(totalSpace >= length) {
                    length *= 2;
                    createArray(length);
                }
                items[freeSpaceI] = item;
                freeSpaceI++;
                return;

            }
        };

        T get(int key)  {

            while(true) {
if(key >= length) return T{};
                if (items == nullptr) {createArray(length);}
                else
                    return items[key];

            }

        };
         int get(T key)  {
             if(items == nullptr) createArray(length);
             int i = 0;
             for(T item : items) {


                 if(key == item) return i;
                 i++;
             }

             return 0;



         };
         void remove(int index) {
             totalSpace--;
             if(items == nullptr) createArray(length);
             freeSpace[index] = false;
             return;
         };
         void remove(T item) {
             totalSpace--;
             for(int i = 0; i < length; i++) {
               if(item == items[i]) {
                   freeSpace[i] = false;
                   return;
               }
           }
             return;
         };
        ~Seq() {
            if(items != nullptr)
            delete[] items;
            items = nullptr;
        };
        Seq(Seq&& other) noexcept {

            items = other.items;
            freeSpace = other.freeSpace;
            freeSpaceI = other.freeSpaceI;
            totalSpace = other.totalSpace;
            length = other.length;

            other.items = nullptr;
            other.freeSpace = nullptr;
            other.totalSpace = 0;
            other.freeSpaceI = 0;
            other.length = 0;
        };
        Seq& operator=(Seq&& other) noexcept {
            if (this != &other) {
                delete[] items;
                delete[] freeSpace;

                items = other.items;
                freeSpace = other.freeSpace;
                freeSpaceI = other.freeSpaceI;
                totalSpace = other.totalSpace;
                length = other.length;

                other.items = nullptr;
                other.freeSpace = nullptr;
                other.totalSpace = 0;
                other.freeSpaceI = 0;
                other.length = 0;
            }
            return *this;
        }
        void clear() {
            if(items != nullptr) {
                if constexpr(std::is_pointer_v<T>) {
                    for(int i = 0; i < freeSpaceI; i++) {
                     delete items[i];
                    }
                }

            }
            delete[] items;
            items = nullptr;
            freeSpace = nullptr;
            totalSpace = 0;
            freeSpaceI = 0;
            length = 500;
            createArray(length);
        };

        void createArray(int size) {
          T* newItems = new T[size];
            bool* newSpace = new bool[size];


          if(freeSpace != nullptr) {
              for(int i = 0; i < length; i++) {
                  newItems[i] = items[i];
                  newSpace[i] = freeSpace[i];
              }
              delete[] items;
              delete[] freeSpace;
              items = newItems;
              freeSpace = newSpace;
          } else {
              for(int i = 0; i < size; i++){
                  newSpace[i] = true;
              }
              items = newItems;
              freeSpace = newSpace;
          }


        };

    };
    


}
#endif

