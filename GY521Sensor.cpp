#include "GY521Sensor.h"
#include <math.h>
bool GY521Sensor::begin(){
 Wire.beginTransmission(0x68);
 if(Wire.endTransmission()!=0)return false;
 Wire.beginTransmission(0x68);Wire.write(0x6B);Wire.write(0);
 if(Wire.endTransmission()!=0)return false;
 _healthy=true;return true;
}
void GY521Sensor::loop(){
 if(!_healthy || millis()-_lastRead<40)return;
 _lastRead=millis();
 Wire.beginTransmission(0x68);Wire.write(0x3B);
 if(Wire.endTransmission(false)!=0 || Wire.requestFrom((uint8_t)0x68,(uint8_t)6)!=6){_healthy=false;_valid=false;return;}
 int16_t x=(int16_t)((Wire.read()<<8)|Wire.read());
 int16_t y=(int16_t)((Wire.read()<<8)|Wire.read());
 int16_t z=(int16_t)((Wire.read()<<8)|Wire.read());
 float ax=x/16384.0f,ay=y/16384.0f,az=z/16384.0f;
 float g=sqrtf(ax*ax+ay*ay+az*az);
 _pitch=atan2f(-ax,sqrtf(ay*ay+az*az))*180.0f/PI;
 _roll=atan2f(ay,az)*180.0f/PI;
 _valid=isfinite(g) && g>0.7f && g<1.3f;
}
