#include <IoTStudio.h>
using namespace iotstudio;
// Unique ID per board. Simulated readings; no external wiring or outputs.
const Channel channels[] = {{"temperature_demo",Kind::Number,"C"},{"humidity_demo",Kind::Number,"%"}};
Telemetry studio(Serial,"sdk-demo-01","SDK telemetry demo",channels,2);
unsigned long sample=0;
void setup(){Serial.begin(9600);}
void loop(){
  if(sample%5==0 && !studio.manifest()){delay(1000);return;}
  const Reading values[]={Reading::number(25.0+(sample%10)*0.1),Reading::number(64)};
  if(studio.send(values,2))++sample;else sample=0;
  delay(1000);
}
