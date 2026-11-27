#pragma once
#include <cstring>
#include <cstdint>
#include "arcCpp/struct/Seq.hpp"
 namespace arc::util::io {


    class Writes {
    private:
        std::uint8_t* arrayBytes = nullptr;
        int* sizeArray = new int(0);
        int* pos =  new int(0);
    public:
        Writes(std::uint8_t* threadLocall, ssize_t size) {
            if(arrayBytes == nullptr) {
                arrayBytes = new std::uint8_t[size];
                std::memcpy(arrayBytes, threadLocall, size);
                *sizeArray = size;
            }
        }
        void skipByte(int sizeSkip) {
            if(*pos + sizeSkip >= *sizeArray) {
                return;

            } else *pos += sizeSkip;


        }
        int getOffset() {
            return *pos;
        }
        void l(long i){
            if(arrayBytes == nullptr || *sizeArray < 8 || *pos > *sizeArray) {
                return;

            }
           std::memcpy(arrayBytes + *pos, &i, 8);
            skipByte(8);
            return;


        }
        void i(int i){
            if(arrayBytes == nullptr || *sizeArray < 4 || *pos > *sizeArray) {
                return;

            }
            std::memcpy(arrayBytes + *pos, &i, 4);
            skipByte(4);
            return;


        }
        void ui8(uint8_t i){
            if(arrayBytes == nullptr || *sizeArray < 1 || *pos > *sizeArray) {
                return;

            }
            std::memcpy(arrayBytes + *pos, &i, 1);
            skipByte(1);
            return;


        }

        void i16(std::int16_t i16){ //i это int, 16 это кол-во бит.
            if(arrayBytes == nullptr || *sizeArray < 2 || *pos > *sizeArray) {
                return;

            }

            std::memcpy(arrayBytes + *pos, &i16, 2);
            skipByte(2);
            return;

//Зачем метод? Мне нужен просто метод std::string str()
        }

        void str(std::string str) {

            if(arrayBytes == nullptr || *sizeArray < str.length() || *pos > *sizeArray) {
                return;

            }
            std::memcpy(arrayBytes + *pos, str.data(), str.length());
            skipByte(str.length());
        }
auto toBytes() {

    return arrayBytes;

        }
auto operator=(const Writes& other) {

    return arrayBytes;
        }
        ~Writes(){
            delete[] arrayBytes;
            delete pos;
            delete sizeArray;
        }
    };
 }