// PocketSentinel controlled lab fixture checks; no attack-module dispatch.
#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/wifi/wifi_common.h"
#include "lab_access.h"
#include "tiny_intent.h"

void pocketSentinelMenu() {
  String goal=keyboard("",76,"Lab goal (full exercise)");
  if(TinyIntent::infer(goal)!=3) {
    displayWarning("Choose a full lab exercise",true); return;
  }
  if(WiFi.status()!=WL_CONNECTED) {
    displayInfo("Select your lab Wi-Fi",true);
    wifiConnectMenu(WIFI_MODE_STA);
  }
  if(WiFi.status()!=WL_CONNECTED) return;
  String ssid=keyboard("",32,"Confirm current lab SSID");
  if(ssid!=WiFi.SSID()) {displayError("SSID mismatch",true);return;}
  IPAddress admin,device;
  if(!admin.fromString(keyboard("",15,"Admin fixture IPv4"))||!LabAccess::privateIP(admin)) return;
  if(!device.fromString(keyboard("",15,"Device fixture IPv4"))||!LabAccess::privateIP(device)) return;
  String at=keyboard("",48,"Disposable admin token",true);
  String dt=keyboard("",48,"Disposable device token",true);
  if(!LabAccess::validToken(at)||!LabAccess::validToken(dt)) return;
  if(keyboard("",5,"Two fixture requests: START")!="START") return;
  if(WiFi.SSID()!=ssid) return;
  auto a=LabAccess::request(admin,LabAccess::ADMIN_FIXTURE,at);
  auto d=WiFi.SSID()==ssid?LabAccess::request(device,LabAccess::DEVICE_FIXTURE,dt):LabAccess::NO_ACK;
  at="";dt="";
  String result=String("Admin: ")+LabAccess::label(a)+"\nDevice: "+LabAccess::label(d);
  displayInfo(result,true);
}
