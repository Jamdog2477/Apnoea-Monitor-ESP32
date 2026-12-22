#pragma once
#include <Arduino.h>
#include <Wire.h>
class GY521Sensor {
public:
 bool begin(); void loop();
 bool healthy() const {return _healthy;}
 bool valid() const {return _valid;}
 float pitch() const {return _pitch;}
 float roll() const {return _roll;}
private:
 bool _healthy=false,_valid=false;
 uint32_t _lastRead=0;
 float _pitch=0,_roll=0;
};
