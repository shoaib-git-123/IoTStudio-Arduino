#include <IoTStudio.h>
using namespace iotstudio;
const Channel channels[]={{"distance_demo",Kind::Number,"cm"},{"motion_demo",Kind::Boolean,nullptr},{"room_demo",Kind::Text,nullptr}};
Telemetry studio(Serial,"sdk-typed-01","Typed telemetry demo",channels,3);
unsigned long sample=0;
void setup(){Serial.begin(9600);}
void loop(){
  if(sample%5==0 && !studio.manifest()){delay(1000);return;}
  const Reading values[]={Reading::number(20+(sample%20)),Reading::boolean(sample%2==0),Reading::text("Lab A")};
  if(studio.send(values,3))++sample;else sample=0;
  delay(1000);
}
