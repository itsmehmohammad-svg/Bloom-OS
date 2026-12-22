// BloomNovaS3 | ESP32-S3 + ST7735S 160x128. Keep the board and flash settings from your working build.
// TFT CS 8 DC 9 RESET 10 MOSI 11 CLK 12. Joystick X 6 Y 7 SW 4.
// Hold the stick button to go back. Settings persist. One opt-in NVS Wi-Fi profile (not encrypted by this sketch).
// Tools > Module wiring: left/right selects the module, click tests it.
// RadioLib 8.0.0, RF24 1.6.2, IRremote 4.7.1. Use matching Bloom peers.
// Power OFF before wiring. GPIO numbers below are not physical header positions.
// Shared SPI: SCK 12, MOSI 11, MISO 13 (radios only). Keep TFT SDO disconnected.
// CC1101 CSn 14, SI 11, SO/GDO1 13. GDO0 18 and GDO2 5.
// nRF24L01+ CSN 15, CE 16, IRQ unused. Attach matching antennas before power.
// Both radios use regulated 3.3V and common GND. Never feed bare modules 5V.
// PA/LNA: separate 3.3V regulator sized for peak load, 10uF + 100nF at VCC.
// Add 10k pull-ups to 3.3V on each CS and 10k pull-down on CE during reset.
// Bare IR LED rated >=10mA: 3V3 -> 220 ohm -> anode, cathode -> NPN collector.
// GPIO17 -> 1k -> base, emitter -> GND. Check transistor pinout. 10k base to GND.
// Joystick supply 3.3V, common ground. Keep existing TFT power/backlight wiring.
#include <Arduino.h>
#include <SPI.h>
#include <WiFi.h>
#include <Preferences.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include <esp_system.h>
#include <esp_wifi.h>
#include <esp_event.h>
#include <esp_netif.h>
#include <esp_idf_version.h>
#include <WebServer.h>
#include <time.h>
#include <esp_http_client.h>
#if __has_include(<ping/ping_sock.h>)
#include <ping/ping_sock.h>
#include <lwip/ip_addr.h>
#define BLOOM_PING 1
#endif
#if CONFIG_MBEDTLS_CERTIFICATE_BUNDLE
#include <esp_crt_bundle.h>
#endif
#include <RadioLib.h>
#include <RF24.h>
#define DISABLE_CODE_FOR_RECEIVER
#include <IRremote.hpp>
static volatile bool ccReady=false;
static void IRAM_ATTR onBloomPacket(){ccReady=true;}

class BloomApp {
  Adafruit_ST7735 lcd{&SPI,8,9,10};
  GFXcanvas16 ui{160,128}, old{160,128};
  uint16_t *gameCopy=nullptr;
  Preferences store;
  enum Page {ROOT,LINK,HEALTH,IRMENU,SUBMENU,NRFMENU,ARCADE,TOOLS,INFO,STYLE,SETTINGS,
    REMOTE,RECENT,ROOMS,LOGS,DETAIL,PLOT,NAMEKEY,PASSKEY,RGBEDIT,JOYTEST,
    STOPWATCH,COUNTDOWN,LIGHT,CALC,RESETASK,PLAY,LOCKED,PICK,AUDIT,SHARE,SPEED,SAVEASK,FORGET,LIVE,MESSAGE,GRAPH,WIRING,PET,ARCHIVE,RECORD,SPIKES,PERIM,STUDIO,NECEDIT,BONUS,LAYOUT,CLOCKAPP,GUARD,DEVICES,TVAPP,ACAPP,IRLOG,PLUSGAME,OPENASK,TVLIST,ACLIST,NPAGES};
  int page=ROOT, sel[NPAGES]={},parent[NPAGES]={};
  struct Options {
    uint8_t theme=0,dim=10,big=0,anim=2,flip=0,invX=0,invY=0,
      sensitivity=2,repeat=1,idle=2,boot=1,warn=2,retry=1,r=31,g=36,b=22;
  } opt;
  bool storageOK=false,pending=false,dirty=true,asleep=false,waitRelease=false;
  uint32_t saveAt=0,idleAt=0,heldAt=0,repeatAt=0,redrawAt=0,toastAt=0;
  int cx=0,cy=0,x=0,y=0,dir=0,lastDir=0,slideDir=0;
  bool held=false,longPress=false;
  String toast="";
  const char *root[16]={"Wi-Fi","Link health","IR","Sub GHz","NRF","Arcade","Tools","System","Appearance","Settings","Pets","Theme Studio","Clock","Guardian","Vault Run","All Apps"};
  const char *themes[9]={"Sakura","Ocean","Lime","Ember","Neon","Midnight","Ice","Berry","Custom"};
  const uint16_t accents[8]={0xFDB9,0x3FDF,0xBFE3,0xFC67,0xFFF0,0xBD7F,0xBFFF,0xFAF1};
  const uint16_t tops[8]={0x8090,0x0250,0x12C5,0x78A1,0x5815,0x288D,0x12D3,0x800B};
  const char *kb[4]={
 "1234567890qwertyuiopasdfghjkl-zxcvbnm._@",
 "1234567890QWERTYUIOPASDFGHJKL-ZXCVBNM._@",
 "1234567890!@#$%^&*()-_=+[]{};:'\",.<>/?\\|",
 "1234567890~`!@#$%^&*()_+-=[]{}:;.,?/<>|\\"
  };
  const char *actions[5]={"Aa","#+","SPC","DEL","OK"};
  int row=0,col=0,layer=0;
  char ssid[33]={},pass[64]={},edit[64]={},recent[4][33]={};
  int recentCount=0,phase=0,signalDb=0,worst=0,best=0,drops=0,samples=0;
  int history[72]={},head=0,roomValue[12]={},threshold=0;
  long sum=0;
  uint32_t started=0,netAt=0,connectedAt=0;
  bool weak=false;
  String status="Offline",events[12];
  int logs=0;
  const char *irNames[7]={"TV","AC","Fan","Projector","Soundbar","LED lights","Player"};
  const char *subNames[6]={"Garage","Gate","Door sensor","Window","Doorbell","Weather"};
  const char *nrfNames[5]={"Help button","Sensor node","ESP32-C3","Parcel box","Link test"};
  int family=0,device=0,liveMode=0;

  uint32_t clockStart=0,elapsed=0,lap=0,timerStart=0,remaining=60000;
  bool running=false,counting=false;
  int calcIndex=0,op=-1;
  long lhs=0,rhs=0;
  bool newNum=false;
  uint16_t accent=0,fg=0,soft=0,bg=0,panel=0,dark=0;
  int game=0,score=0,high[6]={},ship=80,rockX[4],rockY[4],shield=0;
  int sx[320],sy[320],len=0,heading=1,nextHeading=1,foodX=0,foodY=0;
  int ballX=80,ballY=50,vx=2,vy=2,bat=80;
  float px=2.5f,py=2.5f,angle=0,ex=6.5f,ey=2.5f;
  int life=3,flash=0;
  bool over=false,autoFire=false;
  uint32_t gameAt=0,shotAt=0;

  int limit(int v,int a,int b){ return v<a?a:v>b?b:v; }
  String timeText(uint32_t ms){
    char b[24]; unsigned long s=ms/1000;
    snprintf(b,sizeof(b),"%02lu:%02lu:%02lu",s/3600,(s/60)%60,s%60); return String(b);
  }
  void hint(String s){ toast=s; toastAt=millis(); dirty=true; }
  void note(String s){
    for(int i=11;i>0;i--) events[i]=events[i-1];
    events[0]=timeText(millis()).substring(0,8)+" "+s;
    if(logs<12) logs++;
    if(page==LOGS) dirty=true;
  }
  void saveSoon(){ pending=true; saveAt=millis(); }
  void save(){
    if(!storageOK || store.putBytes("prefs",&opt,sizeof(opt))!=sizeof(opt)) hint("Settings RAM only");
    pending=false;
  }
  void load(){
    storageOK=store.begin("bloom10",false);
    if(!storageOK) return;
    if(store.getBytesLength("prefs")==sizeof(opt)) store.getBytes("prefs",&opt,sizeof(opt));
    if(opt.theme>8 || opt.dim<2 || opt.dim>10 || opt.anim>3 || opt.warn>3 ||
       opt.idle>4 || opt.sensitivity>4 || opt.repeat>2 || opt.flip>3 ||
       opt.big>1 || opt.r>31 || opt.g>63 || opt.b>31) opt=Options();
    if(store.getBytesLength("scores")==4*sizeof(int)) store.getBytes("scores",high,4*sizeof(int));
    if(store.getBytesLength("scores")==sizeof(high)) store.getBytes("scores",high,sizeof(high));
  }
  void calibrate(){
    lcd.fillScreen(0); lcd.setCursor(12,54); lcd.setTextColor(0xFDB9);
    lcd.print("Center stick now");
    delay(650); cx=cy=0;
    for(int i=0;i<80;i++){ cx+=analogRead(6); cy+=analogRead(7); delay(8); }
    cx/=80; cy/=80; dirty=true; waitRelease=true;
  }
  uint16_t tint(uint16_t c,int scale){
    int f=scale*opt.dim;
    return (((c>>11)*f/1000)<<11)|((((c>>5)&63)*f/1000)<<5)|((c&31)*f/1000);
  }
  void palette(){
    uint16_t a=opt.theme==8?(opt.r<<11)|(opt.g<<5)|opt.b:accents[opt.theme];
    accent=tint(a,100); fg=tint(0xffff,100); soft=tint(0xDF7F,92);
    bg=tint(opt.theme==8?a:tops[opt.theme],opt.theme==8?52:100);
    panel=tint(0x1887,100);
    dark=(((a>>11)*3+((a>>5)&63)*3+(a&31))>140)?0x0803:fg;
  }
  void text(int ax,int ay,String s,uint16_t color,int scale=1){
    ui.setTextSize(scale); ui.setCursor(ax,ay); ui.setTextColor(color);
    s.replace("\r"," "); s.replace("\n"," "); ui.print(s.substring(0,limit((ui.width()-ax)/(6*scale),0,26)));
  }
  void center(int yy,String s,uint16_t color,int size=1){
    text(limit((ui.width()-6*size*(int)s.length())/2,0,ui.width()-1),yy,s,color,size);
  }
  void box(int ax,int ay,int w,int h,String s,bool on,int scale=1){
    ui.fillRoundRect(ax,ay,w,h,4,on?accent:panel);
    if((int)s.length()*6*scale>w-4) scale=1;
    s=s.substring(0,(w-3)/(6*scale));
    text(ax+(w-6*scale*(int)s.length())/2,ay+(h-8*scale)/2,s,on?dark:fg,scale);
  }
  void push(uint16_t *p){
    lcd.startWrite(); lcd.setAddrWindow(0,0,160,128);
    lcd.writePixels(p,20480,true); lcd.endWrite();
  }
  void show(){
    alarmBanner();
    uint16_t *a=old.getBuffer(),*b=ui.getBuffer();
    if(slideDir && opt.anim){
      int frames=opt.anim==1?4:opt.anim==2?7:11,done=0;
      for(int s=1;s<frames;s++){
        float t=(float)s/frames;
        int shift=(int)(160*t*t*(3-2*t)),n=shift-done;
        for(int j=0;j<128;j++){
          uint16_t *p=a+j*160,*q=b+j*160;
          if(slideDir>0){ memmove(p,p+n,2*(160-n)); memcpy(p+160-n,q+done,2*n); }
          else{ memmove(p+n,p,2*(160-n)); memcpy(p,q+160-shift,2*n); }
        }
        done=shift; push(a);
      }
    }
    push(b); slideDir=0; dirty=false;
  }
  void go(int dest,bool forward=true){
    dockShift=0;
    memcpy(old.getBuffer(),ui.getBuffer(),40960);
    if(forward){ parent[dest]=page; sel[dest]=0; }
    page=dest; slideDir=forward?1:-1; dirty=true; toast=""; waitRelease=true;
  }
  void back(){
    if(page==SPIKES || page==PERIM){beacon=false;stopRadio();radioState="Idle";}
    if(page==PET)savePet();
    if(page==GRAPH){stopRadio();khz=beforeGraphKHz;channel=beforeGraphChannel;radioState="Idle";}
    if(page==SUBMENU || page==NRFMENU){stopRadio();radioState="Idle";}
    if(page==PICK){ for(int i=0;i<32;i++){choices[i]="";secureChoice[i]=false;} found=0; }
    if(page==SPEED) stopSpeed();
    if(page==LOCKED){ go(ROOT,false); return; }
    if(page==ROOT){pickerHome();return;}
    if(keyboard()) memset(edit,0,sizeof(edit));
    bool petWarning=page==PET && petChanged;
    go(parent[page],false);
    if(petWarning)hint("Pets RAM only");
  }
  void keyScreen(){
    bool pw=page==PASSKEY;
    int n=strlen(edit);
    int w=ui.width(),keyW=w/10; text(4,3,pw?"PASSWORD":page==MESSAGE?"PEER TEXT":"NETWORK NAME",fg);
    text(w-40,3,String(n)+(page==NAMEKEY?"/32":page==MESSAGE?"/26":"/63"),soft);
    String view="";
    for(int i=limit(n-(w/6-3),0,n);i<n;i++) view+=pw?'*':edit[i];
    text(4,16,view+"_",fg);
    for(int i=0;i<40;i++) box((w-keyW*10)/2+keyW*(i%10),29+16*(i/10),keyW-1,14,String(kb[layer][i]),row*10+col==i);
    for(int i=0;i<5;i++) box(1+(w/5)*i,94,w/5-2,17,actions[i],row==4 && col==i);
  }
  void keyClick(){
    int n=strlen(edit);
    if(row==4){
      if(col==0){ layer=layer==1?0:1; return; }
      if(col==1){ layer=layer==2?3:2; return; }
      if(col==3){ if(n) edit[n-1]=0; return; }
      if(col==4){
        if(page==NAMEKEY){
          if(strcmp(ssid,edit)){ memset(pass,0,sizeof(pass)); requiresKey=false; }
          snprintf(ssid,sizeof(ssid),"%.32s",edit); sel[LINK]=2;
        }else if(page==MESSAGE){ radioText[family-1]=edit; }else{ strcpy(pass,edit); sel[LINK]=3; }
        back(); return;
      }
    }
    if(n<(page==NAMEKEY?32:page==MESSAGE?26:63)){ edit[n]=row==4?' ':kb[layer][10*row+col]; edit[n+1]=0; }
    else hint("Field full");
  }

  // Station-only measurements. The picker retains only display names and password requirements.
  struct Profile { char name[33]; char pw[64]; } saved={};
  struct Trust { char name[33]; uint8_t mac[6]; int auth; } trusted={};
  String choices[32],authText="--",watch="No baseline",speedText="Press Start";
  bool secureChoice[32]={},finding=false,requiresKey=false;
  int found=0,authMode=-1,burst=0,reason=0;
  uint32_t lossTimes[3]={}; int lossCount=0;
  uint32_t csvAt=0,nextRetry=0;
  bool csv=false,changedAP=false,route=false,testing=false;
  volatile uint32_t lostCode=0;
  uint8_t currentMac[6]={};
  String radioText[2],hotName="",hotKey="";
  uint32_t testAt=0;
  WebServer http{8080};
  String authName(int a){
    switch(a){
      case WIFI_AUTH_OPEN:return "Open";
      case WIFI_AUTH_WEP:return "WEP";
      case WIFI_AUTH_WPA_PSK:return "WPA";
      case WIFI_AUTH_WPA2_PSK:return "WPA2";
      case WIFI_AUTH_WPA_WPA2_PSK:return "WPA/WPA2";
      case WIFI_AUTH_WPA3_PSK:return "WPA3";
      case WIFI_AUTH_WPA2_WPA3_PSK:return "WPA2/WPA3";
      default:return "Other";
    }
  }
  static void onLoss(void *arg,esp_event_base_t,int32_t,void *data){
    if(data) static_cast<BloomApp*>(arg)->lostCode=static_cast<wifi_event_sta_disconnected_t*>(data)->reason;
  }
  void audit(){
    wifi_ap_record_t ap={};
    if(esp_wifi_sta_get_ap_info(&ap)!=ESP_OK){authMode=-1;authText="--";watch="No reading";return;}
    authMode=ap.authmode;
    authText=authName(authMode);
    memcpy(currentMac,ap.bssid,6);
    bool known=trusted.name[0] && !strcmp(trusted.name,ssid);
    bool different=known && (memcmp(currentMac,trusted.mac,6) || trusted.auth!=authMode);
    watch=!known?"No baseline":different?"AP changed":"AP matches";
    if(different && !changedAP){ note("AP changed"); hint("Check AP / roaming"); }
    changedAP=different;
  }
  void trustHere(){
    if(phase!=3 || authMode<0){ hint("Connect first"); return; }
    strcpy(trusted.name,ssid); memcpy(trusted.mac,currentMac,6); trusted.auth=authMode;
    bool ok=storageOK && store.putBytes("base",&trusted,sizeof(trusted))==sizeof(trusted);
    audit(); hint(ok?"Baseline saved":"Baseline RAM only");
  }
  void readProfile(){
    if(!storageOK) return;
    if(store.getBytesLength("base")==sizeof(trusted)) store.getBytes("base",&trusted,sizeof(trusted));
    trusted.name[32]=0;
    if(store.getBytesLength("join")==sizeof(saved)) store.getBytes("join",&saved,sizeof(saved));
    saved.name[32]=0; saved.pw[63]=0;
    if(saved.name[0]){
      strcpy(ssid,saved.name); strcpy(pass,saved.pw);
      requiresKey=pass[0]; if(nova.autoJoin && nova.wifi)startJoin();
    }
  }
  void saveJoined(){
    if(!storageOK || phase!=3){ hint("Join first / NVS");return; }
    if(!pass[0]){hint("Protected Wi-Fi only");return;}
    Profile next={}; strcpy(next.name,ssid); strcpy(next.pw,pass);
    if(store.putBytes("join",&next,sizeof(next))==sizeof(next)){
      saved=next;nova.autoJoin=1;if(saveNova())hint("Auto-join saved");
    }else hint("Save failed");
    memset(&next,0,sizeof(next));
  }
  void startJoin(bool confirmed=false){
    if(!nova.wifi){hint("Enable in Guardian");return;}
    if(finding){hint("Wait for Wi-Fi");return;}
    if(!ssid[0]){ hint("Choose network");return; }
    if((requiresKey||pass[0]) && strlen(pass)<8){hint("Need 8-63 characters");return;}
    if(!requiresKey && !pass[0] && !confirmed){go(OPENASK);return;}
    if(phase) disconnectLink();
    clearStats();burst=0;lossCount=0;reason=0;changedAP=false;lostCode=0;nextRetry=0;phase=1;started=millis();status="Joining...";
    note("Joining");dirty=true;
  }
  int choiceDb[32]={},choiceAuth[32]={};
  void beginPicker(){
    if(!nova.wifi){hint("Enable in Guardian");return;}
    if(route || testing || phase==1 || phase==2 || phase==4){hint("Stop share/test/join");return;}
    if(finding) return;
    nextRetry=0;
    for(int i=0;i<32;i++){choices[i]="";secureChoice[i]=false;}
    found=0;sel[PICK]=0;
    WiFi.scanDelete();
    finding=WiFi.scanNetworks(true,false)==WIFI_SCAN_RUNNING;
    if(page!=PICK) go(PICK);
    if(!finding) hint("Retry refresh");
  }
  void pollPicker(){
    if(!finding) return;
    int n=WiFi.scanComplete();
    if(n==WIFI_SCAN_RUNNING) return;
    finding=false;
    if(page==PICK){
      for(int i=0;i<n && found<32;i++){
        String s=WiFi.SSID(i);
        if(!s.length() || s.length()>32) continue;
        int j=0;while(j<found && !(choices[j]==s)) j++;
        if(j==found){choices[found++]=s;choiceDb[j]=WiFi.RSSI(i);choiceAuth[j]=WiFi.encryptionType(i);}
        secureChoice[j]=secureChoice[j] || WiFi.encryptionType(i)!=WIFI_AUTH_OPEN;
      }
      sel[PICK]=0;dirty=true;
      if(!found) hint("None - refresh");
    }
    WiFi.scanDelete();
  }
  void chooseNetwork(int k){
    if(finding)return;
    if(k>=found){beginPicker();return;}
    if(phase==3 && choices[k]==ssid){back();hint("Already joined");return;}
    bool secured=secureChoice[k];
    String name=choices[k];
    if(phase) disconnectLink();
    nextRetry=0;
    name.toCharArray(ssid,sizeof(ssid));memset(pass,0,sizeof(pass));requiresKey=secured;
    back(); sel[LINK]=3;
    if(secured){row=col=layer=0;memset(edit,0,sizeof(edit));go(PASSKEY);}
    else hint("Confirm open join");
  }
  void serialStats(uint32_t now){
    if(!csv || now-csvAt<5000)return;
    csvAt=now;
    Serial.printf("%lu,%d,%d,%d,%d,%d,%d\n",(unsigned long)now,phase==3,
      phase==3?signalDb:0,drops,reason,phase==3 && changedAP,burst>=3);
  }
  // A single phone can join the private AP. Routing is optional at core build time.
  bool startRouter(){
#if defined(CONFIG_LWIP_IPV4_NAPT) && CONFIG_LWIP_IPV4_NAPT && ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5,2,0)
    if(phase!=3 || finding || testing){hint("Join Wi-Fi first");return false;}
    hotName=String("Bloom-")+String(esp_random()%9000+1000);
    hotKey="";
    const char abc[]="abcdefghijkmnpqrstuvwxyz23456789";
    for(int i=0;i<12;i++) hotKey+=abc[esp_random()%(sizeof(abc)-1)];
    IPAddress local=WiFi.localIP();
    IPAddress ip=local[0]==192?IPAddress(172,29,44,1):IPAddress(192,168,47,1);
    IPAddress dns=WiFi.dnsIP();
    if(!WiFi.softAP(hotName.c_str(),hotKey.c_str(),1,0,1) ||
       !WiFi.softAPConfig(ip,ip,IPAddress(255,255,255,0))){
      stopRouter();hint("AP start failed");return false;
    }
    esp_netif_t *ap=esp_netif_get_handle_from_ifkey("WIFI_AP_DEF");
    if(!ap){stopRouter();hint("Missing AP");return false;}
    esp_netif_dns_info_t d={};
    d.ip.type=ESP_IPADDR_TYPE_V4; d.ip.u_addr.ip4.addr=(uint32_t)dns;
    esp_netif_dhcps_stop(ap);
    uint8_t give=2;
    bool ok=esp_netif_dhcps_option(ap,ESP_NETIF_OP_SET,ESP_NETIF_DOMAIN_NAME_SERVER,&give,sizeof(give))==ESP_OK;
    ok=ok && esp_netif_set_dns_info(ap,ESP_NETIF_DNS_MAIN,&d)==ESP_OK;
    ok=ok && esp_netif_dhcps_start(ap)==ESP_OK;
    if(!ok || esp_netif_napt_enable(ap)!=ESP_OK){stopRouter();hint("Routing unavailable");return false;}
    route=true; note("Share on");return true;
#else
    hint("NAPT unavailable");return false;
#endif
  }
  void stopRouter(){
#if defined(CONFIG_LWIP_IPV4_NAPT) && CONFIG_LWIP_IPV4_NAPT && ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5,2,0)
    esp_netif_t *ap=esp_netif_get_handle_from_ifkey("WIFI_AP_DEF");
    if(ap && route) esp_netif_napt_disable(ap);
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
#endif
    route=false;hotName="";hotKey="";dirty=true;
  }
  // Self-hosted, time-limited local download. No CPU-intensive generation or Internet payload.
  // Local snapshots for four joined SSIDs. No keys in these records.
  struct Snapshot {
    char name[33],ip[16],gateway[16],dns[16],mask[16],mac[18];
    int auth,ch,rssi,lo,hi,avg,loss,why,rooms[12];
    uint32_t uptime;
    float down,up,lan;
  } snap[4]={};
  int showing=0;
  uint32_t lastWrite=0;
  bool diskOK=false;
  void loadHistory(){
    if(!storageOK || store.getBytesLength("links2")!=sizeof(snap))return;
    if(store.getBytes("links2",snap,sizeof(snap))!=sizeof(snap)){memset(snap,0,sizeof(snap));return;}
    diskOK=true;
    for(int i=0;i<4 && snap[i].name[0];i++){
      Snapshot &a=snap[i];a.name[32]=a.ip[15]=a.gateway[15]=a.dns[15]=a.mask[15]=a.mac[17]=0;
      strcpy(recent[recentCount++],a.name);
    }
  }
  void recall(){
    int i=0;while(i<4 && strcmp(snap[i].name,ssid))i++;
    Snapshot a={};if(i<4)a=snap[i];else i=3;
    for(;i>0;i--)snap[i]=snap[i-1];
    snap[0]=a;strcpy(snap[0].name,ssid);
    memcpy(roomValue,a.rooms,sizeof(roomValue));
  }
  void checkpoint(bool lost=false){
    if(phase!=3 || !ssid[0] || strcmp(ssid,snap[0].name))return;
    Snapshot &a=snap[0];
    if(!lost){
      WiFi.localIP().toString().toCharArray(a.ip,16);
      WiFi.gatewayIP().toString().toCharArray(a.gateway,16);
      WiFi.dnsIP().toString().toCharArray(a.dns,16);
      WiFi.subnetMask().toString().toCharArray(a.mask,16);
      WiFi.BSSIDstr().toCharArray(a.mac,18);
      a.ch=WiFi.channel();a.auth=authMode;a.rssi=signalDb;
    }
    a.lo=worst;a.hi=best;a.avg=samples?sum/samples:0;
    a.loss=drops;a.why=reason;a.uptime=(millis()-connectedAt)/1000;
    memcpy(a.rooms,roomValue,sizeof(roomValue));
    lastWrite=millis();
    diskOK=storageOK && store.putBytes("links2",snap,sizeof(snap))==sizeof(snap);
    if(!diskOK)hint("History RAM only");
  }
  String rate(float x){return x>0?String(x,2)+" Mbps":String("--");}
  String recordLabel(int k){
    Snapshot &a=snap[showing];
    switch(k){
      case 0:return a.name;
      case 1:return String("IP ")+a.ip;
      case 2:return String("GW ")+a.gateway;
      case 3:return String("DNS ")+a.dns;
      case 4:return String("Mask ")+a.mask;
      case 5:return a.mac;
      case 6:return authName(a.auth)+" CH "+a.ch;
      case 7:return String("RSSI ")+a.rssi+" dBm";
      case 8:return String("Min/avg/max ")+a.lo+"/"+a.avg+"/"+a.hi;
      case 9:return String("Drops ")+a.loss+" code "+a.why;
      case 10:return String("Link ")+a.uptime+"s";
      case 11:return String("Down ")+rate(a.down);
      case 12:return String("Up ")+rate(a.up);
      case 13:return String("LAN ")+rate(a.lan);
      default:return String("Room ")+(k-13)+(a.rooms[k-14]?String("  ")+a.rooms[k-14]+" dBm":String("  --"));
    }
  }
  // Manual HTTPS test. Time the payload after TLS setup. Upload includes server acknowledgement.
  void nativeTest(bool upload){
    if(phase!=3 || WiFi.status()!=WL_CONNECTED){hint("Join first");return;}
    stopSpeed();
#if CONFIG_MBEDTLS_CERTIFICATE_BUNDLE
    speedText="Setting clock";draw();
    if(time(nullptr)<1700000000){
      configTime(0,0,"time.cloudflare.com","pool.ntp.org");
      for(int i=0;i<60 && time(nullptr)<1700000000;i++)delay(100);
      if(time(nullptr)<1700000000){speedText="Clock sync failed";hint(speedText);return;}
    }
    speedText=upload?"Uploading...":"Downloading...";draw();
    esp_http_client_config_t cfg={};
    cfg.url=upload?"https://speed.cloudflare.com/__up":"https://speed.cloudflare.com/__down?bytes=2097152";
    cfg.method=upload?HTTP_METHOD_POST:HTTP_METHOD_GET;
    cfg.crt_bundle_attach=esp_crt_bundle_attach;
    cfg.timeout_ms=5000;cfg.disable_auto_redirect=true;
    auto h=esp_http_client_init(&cfg);
    if(!h){hint("HTTP init failed");speedText="Init failed";return;}
    esp_http_client_set_header(h,"Accept-Encoding","identity");
    if(upload)esp_http_client_set_header(h,"Content-Type","application/octet-stream");
    static char block[1024];memset(block,0,sizeof(block));
    const int goal=upload?1048576:2097152;
    uint32_t start=millis();
    bool ok=esp_http_client_open(h,upload?goal:0)==ESP_OK;
    start=millis();int sent=0,received=0;
    while(ok && upload && sent<goal && millis()-start<20000){
      int n=esp_http_client_write(h,block,limit(goal-sent,0,1024));
      if(n<=0)ok=false;else sent+=n;
    }
    if(upload && sent!=goal)ok=false;
    if(ok && esp_http_client_fetch_headers(h)<0)ok=false;
    int code=esp_http_client_get_status_code(h);
    if(!upload)start=millis();
    ok=ok && code>=200 && code<300;
    while(ok && !upload && received<goal && millis()-start<20000){
      int n=esp_http_client_read(h,block,limit(goal-received,0,1024));
      if(n<=0)ok=false;else received+=n;
    }
    uint32_t ms=millis()-start;
    esp_http_client_close(h);esp_http_client_cleanup(h);
    if(!ok || !ms || (!upload && received!=goal) || WiFi.status()!=WL_CONNECTED){
      speedText=code>0?String("Incomplete ")+code:String("TLS/network error");hint(speedText);
    }else{
      float value=goal*0.008f/ms;
      (upload?snap[0].up:snap[0].down)=value;
      speedText=String(upload?"Up ":"Down ")+rate(value);checkpoint();note(speedText);
      if(diskOK)hint(speedText);
    }
    idleAt=millis();waitRelease=true;dirty=true;
#else
    speedText="TLS bundle needed";hint(speedText);
#endif
  }

  // Passive nRF threshold windows and a cooperative CC1101 heartbeat.
  uint32_t checkAt=0,seenAt=0,startedCheck=0,lastBeat=0;
  int windows=0,hits=0,edges=0,beats=0,gaps=0,linkID=1;
  bool highNow=false,beacon=false,missing=false;
  String beatText(){return String("PIP-")+linkID;}
  void openCheck(int dest){
    stopRadio();go(dest);beacon=missing=highNow=false;
    windows=hits=edges=beats=gaps=0;startedCheck=checkAt=millis();
    startRadio();
  }
  void fieldTick(uint32_t now){
    if(page==SPIKES && active==1 && now-checkAt>=100 && windows<100){
      checkAt=now;
      bool above=rf.testRPD();rf.stopListening();rf.startListening();
      windows++;if(above)hits++;if(above && !highNow)edges++;
      highNow=above;
      if(windows==100)stopRadio();
      dirty=true;
    }
    if(page!=PERIM || active!=0)return;
    if(beacon && now-lastBeat>=10000){
      lastBeat=now;
      if(!sendFrame('H',beatText()))beacon=false;
    }
    if(!beacon && beats && !missing && now-seenAt>=35000){
      missing=true;gaps++;note("Heartbeat missed");hint("Peer link lost");dirty=true;
    }
  }
  void fieldDraw(){
    bool sp=page==SPIKES;
    center(4,sp?"2.4 GHz spikes":"Perimeter check",fg);
    center(19,tuning(),soft);
    if(sp && windows==100){
      center(35,"Test complete",accent);
    }else if(active<0){
      center(43,radioState,fg);center(73,"Click to retry",accent);
      center(ui.height()-12,"Hold back",soft);show();return;
    }else if(sp)center(35,String("RX windows ")+windows+"/100",accent);
    if(sp){
      center(52,String("High ")+hits+" / "+windows,fg);
      center(68,String("High runs ")+edges,fg);
      center(85,String("Time ")+(checkAt-startedCheck)/1000+"s",soft);
      center(ui.height()-12,"Click reset / hold",fg);
    }else{
      center(35,String("ID ")+linkID+(beacon?"  BEACON":"  MONITOR"),accent);
      center(50,beacon?String("10 s interval"):!beats?String("Waiting for peer"):missing?String("LINK LOST"):String("Last ")+(millis()-seenAt)/1000+" s",missing?0xf980:fg);
      center(64,beacon?radioState:String("RX ")+beats+"  Gaps "+gaps,fg);
      center(79,beacon?String("Click stops TX"):String("L/R ID  Click TX"),soft);
      center(94,beacon?String("Beacon active"):String("35 s loss timeout"),soft);
      center(ui.height()-12,"Hold to stop / back",fg);
    }
    show();
  }

  void setupSpeed(){
    http.on("/",HTTP_GET,[this](){
      http.sendHeader("Cache-Control","no-store");
      http.send(200,"text/html","<meta name=viewport content='width=device-width'><body style='background:#241231;color:#ffb9e1;font:20px system-ui;padding:20px'><h2>Bloom / LAN</h2><p>1 MiB from your ESP32</p><button onclick='run(this)'>Measure download</button><p id=r></p><script>async function run(b){b.disabled=true;let t=performance.now();try{let a=await(await fetch('/data',{cache:'no-store'})).arrayBuffer();r.innerText=a.byteLength==1048576?(8388.608/(performance.now()-t)).toFixed(2)+' Mbps':'Incomplete'}catch(e){r.innerText='Test stopped'}b.disabled=false}</script>");
    });
    http.on("/data",HTTP_GET,[this](){
      static uint8_t chunk[1024]={};
      http.sendHeader("Cache-Control","no-store");http.setContentLength(1048576);
      http.send(200,"application/octet-stream","");
      auto client=http.client();
      uint32_t t=millis();size_t bytes=0;
      while(bytes<1048576 && client.connected() && millis()-t<9000){
        size_t written=client.write(chunk,limit(1048576-(int)bytes,0,1024));
        if(!written)break;
        bytes+=written;if((bytes%16384)==0)delay(1);
      }
      uint32_t dt=millis()-t;
      speedText=bytes==1048576 && dt?String(8388.608f/dt,2)+" Mbps TX":String("Incomplete");
      client.stop();if(bytes==1048576 && dt){snap[0].lan=8388.608f/dt;checkpoint();}dirty=true;
    });
  }
  void stopSpeed(){if(testing)http.stop(); testing=false;dirty=true;}
  void netClick(int k){
    if(k==12){go(GUARD);return;}
    if(!k){ beginPicker();return; }
    if(k==1 || k==2){
      if(phase){hint("Disconnect first");return;}
      nextRetry=0;
      row=col=layer=0; strcpy(edit,k==1?ssid:pass);
      go(k==1?NAMEKEY:PASSKEY);
    }else if(k==3){
      if(phase) disconnectLink();else startJoin();
    }else if(k==4)go(DETAIL);
    else if(k==5){if(phase!=3)hint("Join first");else go(SAVEASK);}
    else if(k==6){
      if(phase==3 && !finding){go(SPEED);speedText="Select test";}
      else hint("Join Wi-Fi first");
    }else if(k==7)go(SHARE);
    else if(k==8){if(!phase && recentCount){nextRetry=0;go(RECENT);}else hint(phase?"Disconnect first":"No recent names");}
    else if(k==9)go(FORGET);
    else if(k==10)go(HEALTH);
    else if(k==11){if(recentCount)go(ARCHIVE);else hint("No history yet");}
  }

  // Two extra games: brick breaker and a sliding tile puzzle.
  bool bricks[36]={};
  int tiles[9]={},gap=8;
  void swapTile(int step){
    int j=gap+step;
    if(j<0 || j>8 || (abs(step)==1 && gap/3!=j/3))return;
    tiles[gap]=tiles[j];tiles[j]=0;gap=j;
  }
  void tileMove(int d){
    if(over)return;
    swapTile(abs(d)==1?d:(d>0?3:-3));
    bool done=true;
    for(int i=0;i<8;i++)if(tiles[i]!=i+1)done=false;
    if(done){score=1;endGame();}
  }
  void initExtra(){
    if(game==4){
      for(int i=0;i<36;i++)bricks[i]=true;
      ballY=79;vy=-2;
    }
    if(game==5){
      do{
        for(int i=0;i<8;i++)tiles[i]=i+1;
        tiles[8]=0;gap=8;
        for(int i=0;i<90;i++)swapTile((random(2)?1:-1)*(random(2)?1:3));
      }while(gap==8);
    }
  }
  void breakTick(int step){
    bat=limit(bat+step,16,143);ballX+=vx;ballY+=vy;
    if(ballX<3 || ballX>156){vx=-vx;ballX=limit(ballX,3,156);}
    if(ballY<21)vy=abs(vy);
    if(ballY>=100 && vy>0 && abs(ballX-bat)<18 && ballY<=104){
      vy=-abs(vy);ballY=99;vx=ballX<bat?-2:2;
    }
    int j=ballY>=22 && ballY<58 && ballX>=4 && ballX<157?((ballY-22)/9)*9+(ballX-4)/17:-1;
    if(j>=0 && j<36 && bricks[j]){
      bricks[j]=false;score++;vy=-vy;
      if(score==36)endGame();
    }
    if(ballY>111)endGame();
  }
  void extraDraw(){
    if(game==4){
      for(int i=0;i<36;i++)if(bricks[i])
        ui.fillRoundRect(4+(i%9)*17,22+(i/9)*9,15,7,2,i/9%2?accent:soft);
      ui.fillCircle(ballX,ballY,3,fg);ui.fillRoundRect(bat-16,104,32,6,2,accent);
    }else{
      for(int i=0;i<9;i++)box(31+(i%3)*33,19+(i/3)*31,31,29,tiles[i]?String(tiles[i]):String(""),tiles[i]!=0,2);
    }
  }
  bool keyboard(){return page==NAMEKEY || page==PASSKEY || page==MESSAGE;}

  String extraLabel(int k){
    if(page==ARCHIVE)return snap[k].name;
    if(page==RECORD)return recordLabel(k);
    if(page==PICK){
      if(finding)return "Looking...";
      if(k==found)return "Refresh list";
      return String(secureChoice[k]?"+ ":"  ")+choices[k];
    }
    if(page==SAVEASK)return k?"Save & auto-join":"Cancel";
    if(page==FORGET)return k?"Forget all":"Cancel";
    if(page==SPEED){
      if(k==11)return gatewayResult;
      if(k==7)return "HTTPS latency";
      if(k==8)return rtt<0?String("Latency --"):String("HTTPS ")+rtt+" ms";
      if(k==9)return jitterMs<0?String("Jitter --"):String("Jitter ")+jitterMs+" ms";
      if(k==10)return phase==3?quality(signalDb):String("Offline");
      if(k==0)return "Download 2 MiB";
      if(k==1)return "Upload 1 MiB";
      if(k==2)return testing?"Stop LAN test":"Start LAN test";
      if(k==3)return testing?WiFi.localIP().toString()+":8080":speedText;
      if(k==4)return String("Down ")+rate(snap[0].down);
      if(k==5)return String("Up ")+rate(snap[0].up);
      return String("LAN ")+rate(snap[0].lan);
    }
    if(page==SHARE){
      if(!k)return route?"Stop sharing":"Start sharing";
      if(!route)return k==1?"One phone":k==2?"Needs NAT support":"Off until started";
      if(k==1)return hotName;
      if(k==2)return String("Key ")+hotKey;
      return String("Phones ")+WiFi.softAPgetStationNum();
    }
    if(page==AUDIT){
      switch(k){
        case 0:return phase==3?String("Auth ")+authText:String("Offline");
        case 1:return phase!=3?"--":authMode==WIFI_AUTH_OPEN?"Open network":authMode==WIFI_AUTH_WEP || authMode==WIFI_AUTH_WPA_PSK?"Legacy protection":authMode==WIFI_AUTH_WPA_WPA2_PSK?"Legacy mixed":"Check router settings";
        case 2:return phase==3?watch:String("No link");
        case 3:return "Trust current AP";
        case 4:return "Clear baseline";
        case 5:return String("Last reason ")+reason;
        case 6:return String("60s losses ")+burst+(burst>=3?"+":"");
        default:return burst>=3?"Repeated drops!":"No drop burst";
      }
    }
    if(page==LIVE)return liveLabel(k);

    return "";
  }
  void extraClick(int k){
    switch(page){
      case PICK:chooseNetwork(k);break;
      case SAVEASK:back();if(k)saveJoined();break;
      case FORGET:
        back();
        if(k){
          disconnectLink();clearStats();memset(ssid,0,sizeof(ssid));memset(pass,0,sizeof(pass));
          memset(&saved,0,sizeof(saved));memset(&trusted,0,sizeof(trusted));
          memset(recent,0,sizeof(recent));recentCount=0;requiresKey=false;changedAP=false;
          memset(snap,0,sizeof(snap));diskOK=false;
          known=Known();visitor=seen=0;memset(visitors,0,sizeof(visitors));
          if(storageOK){store.remove("known1");store.remove("join");store.remove("base");store.remove("links2");}
          hint(storageOK && (store.getBytesLength("links2") || store.getBytesLength("join") || store.getBytesLength("base"))?"Check storage":"Cleared");
        }break;
      case AUDIT:
        if(k==3)trustHere();
        if(k==4){memset(&trusted,0,sizeof(trusted));if(storageOK)store.remove("base");watch="No baseline";changedAP=false;}
        break;
      case SPEED:
        if(k==11){gatewayPing();break;}
        if(k==7){latencyTest();break;}
        if(k<2){nativeTest(k==1);break;}
        if(k!=2){hint(speedText);break;}
        if(testing)stopSpeed();
        else if(phase==3){http.begin();testing=true;testAt=millis();speedText="Ready for phone";}
        else hint("Offline");
        break;
      case SHARE:
        if(k==0){if(route)stopRouter();else startRouter();}
        break;
      case LIVE:liveClick(k);break;

    }
  }
  void statusBar(){
    int w=ui.width();
    text(4,4,title().substring(0,(w-70)/6),fg);
    int bx=w-63;
    text(bx,4,route?"AP":phase==3?"Wi":"--",soft);
    int bars=phase==3?limit((signalDb+100)/12,1,4):0;
    for(int i=0;i<4;i++)ui.fillRect(bx+15+4*i,11-i*2,3,2+i*2,i<bars?accent:panel);
    ui.drawRect(w-26,3,20,11,fg);ui.fillRect(w-6,6,2,5,fg);
    text(w-22,5,"--",fg); // No ADC divider or gauge wired.
    ui.drawFastHLine(5,16,w-10,accent);
  }
  static constexpr int ccCS=14, nrfCS=15, nrfCE=16, irPin=17, misoPin=13;
  String checkResult;
  int readModule(bool cc, uint8_t command){
    int cs=cc?ccCS:nrfCS;
    SPI.beginTransaction(SPISettings(1000000,MSBFIRST,SPI_MODE0));
    digitalWrite(cs,LOW);
    delayMicroseconds(3);
    uint32_t start=micros();
    while(cc && digitalRead(misoPin) && uint32_t(micros()-start)<5000) delayMicroseconds(2);
    int value=-1;
    if(!cc || !digitalRead(misoPin)){
      SPI.transfer(command);
      value=SPI.transfer(0xFF);
    }
    digitalWrite(cs,HIGH);
    SPI.endTransaction();
    delayMicroseconds(5);
    return value;
  }
  void checkModule(){
    int slot=sel[WIRING];
    if(slot==0){
      int part=readModule(true,0xF0), ver=readModule(true,0xF1);
      if(part==0 && ver>0 && ver<255 && ver==readModule(true,0xF1))
        checkResult=String("SPI OK  VER 0x")+String(ver,HEX);
      else checkResult="Check SPI / power";
    }else if(slot==1){
      int aw=readModule(false,0x03), fifo=readModule(false,0x17);
      if(aw>=1 && aw<=3 && (fifo&0x88)==0 && fifo!=0 && aw==readModule(false,0x03))
        checkResult=String("SPI OK  AW ")+(aw+2);
      else checkResult="Check SPI / power";
    }else{
      digitalWrite(irPin,HIGH);
      delay(150);
      digitalWrite(irPin,LOW);
      checkResult="150 ms pulse sent";
    }
    dirty=true;
  }
  void drawWiring(){
    const char *lines[3][6]={
      {"CC1101","SCK 12   SI 11","SO  13   CSn 14","GDO0 18   GDO2 5","3.3V + common GND","Click to check SPI"},
      {"nRF24L01+ PA/LNA","SCK 12   MOSI 11","MISO 13  CSN 15","CE 16    IRQ unused","3.3V + common GND","Click to check SPI"},
      {"IR LED / NPN","17 -> 1k -> base","Emitter -> GND","3V3 -> 220R -> LED+","LED- -> collector","Click to pulse LED"}
    };
    int slot=sel[WIRING];
    for(int i=0;i<6;i++) center(5+14*i,lines[slot][i],i==0?accent:fg);
    center(92,checkResult,accent);
    center(ui.height()-12,"L/R swap   Hold back",soft);
    show();
  }
  void setupModules(){
    for(int pin : {ccCS,nrfCS,8}){
      pinMode(pin,OUTPUT);
      digitalWrite(pin,HIGH);
    }
    pinMode(nrfCE,OUTPUT); digitalWrite(nrfCE,LOW);
    pinMode(irPin,OUTPUT); digitalWrite(irPin,LOW);
  }
  // RadioLib 8 uses integer Hz and bit/s. Use the existing TFT SPI bus.
  Module ccBus{14,18,RADIOLIB_NC,5,SPI,SPISettings(2000000,MSBFIRST,SPI_MODE0)};
  CC1101 cc{&ccBus};
  RF24 rf{16,15,4000000};
  const uint8_t linkAddr[6]="BLM21";
  bool listening=false;
  int active=-1,stepIndex=1,channel=76,irKey=0;
  const int steps[4]={1,10,100,1000};
  int khz=433920;
  uint8_t irBytes[7][4]={}, savedKeys[7]={};
  String radioState="Click to start",inbox[2],peerData[2],lastEvent[2];
  uint32_t packets[2]={},lastSeen[2]={},sampleAt=0;
  int receivedDb=0, rangeHits[10]={},rangeTotal[10]={};
  int chart[24]={},chartN=0;
  bool validFreq(int f){
    return (f>=300000 && f<=348000)||(f>=387000 && f<=464000)||(f>=779000 && f<=928000);
  }
  String tuning(){
    return family==1?String(khz/1000.0,3)+" MHz":String("CH ")+channel+" / "+(2400+channel)+" MHz";
  }
  void readHardwarePrefs(){
    if(!storageOK)return;
    int f=store.getInt("khz",433920),c=store.getInt("chan",76);
    if(validFreq(f))khz=f;
    if(c>=2 && c<=80)channel=c;
    if(store.getBytesLength("nec")==sizeof(irBytes))store.getBytes("nec",irBytes,sizeof(irBytes));
    if(store.getBytesLength("keys")==7)store.getBytes("keys",savedKeys,7);
  }
  void stopRadio(){
    if(active==0){
      cc.clearGdo0Action();cc.standby();
    }else if(active==1){rf.stopListening();rf.powerDown();}
    active=-1;listening=false;ccReady=false;
  }
  bool listenNow(){
    if(active==0){
      ccReady=false;
      cc.setGdo0Action(onBloomPacket,CHANGE);
      int err=cc.startReceive();
      if(err){radioState=String("RX error ")+err;stopRadio();return false;}
    }else if(active==1)rf.startListening();
    else return false;
    listening=true; return true;
  }
  bool startRadio(){
    int r=family-1;
    if(r<0 || r>1)return false;
    if(active==r && listening)return true;
    stopRadio();
    if(!r){
      int ver=readModule(true,0xF1);
      if(readModule(true,0xF0)!=0 || ver<=0 || ver==255){radioState="Check CC wiring";hint(radioState);return false;}
      ConfigFSK_t cfg{};
      cfg.frequency=uint32_t(khz)*1000UL;
      cfg.bitRate=4800;cfg.frequencyDeviation=5000;
      cfg.receiverBandwidth=135000;cfg.power=-10;cfg.preambleLength=16;
      int err=cc.begin(cfg);
      if(!err)err=cc.setSyncWord(0xB1,0x4D);
      if(!err)err=cc.fixedPacketLengthMode(32);
      if(err){radioState=String("CC error ")+err;hint(radioState);return false;}
    }else{
      if(!rf.begin(&SPI) || !rf.isChipConnected()){radioState="Check nRF wiring";hint(radioState);return false;}
      rf.setPALevel(RF24_PA_MIN);
      rf.setChannel(channel);rf.setPayloadSize(32);rf.setAutoAck(page!=SPIKES && page!=GRAPH);
      rf.setRetries(4,5);
      if(!rf.setDataRate(RF24_1MBPS)){radioState="Rate error";hint(radioState);return false;}
      rf.openWritingPipe(linkAddr);rf.openReadingPipe(1,linkAddr);
    }
    active=r;
    if(!listenNow()){hint(radioState);return false;}
    radioState="Listening";dirty=true;return true;
  }
  // 32 bytes. ASCII BLM1, kind, length, then 0..26 printable text bytes.
  bool sendFrame(char kind,String payload){
    if(!payload.length() || payload.length()>26){hint("Need 1-26 chars");return false;}
    if(!startRadio())return false;
    uint8_t frame[32]={'B','L','M','1',uint8_t(kind),uint8_t(payload.length())};
    memcpy(frame+6,payload.c_str(),payload.length());
    listening=false;
    bool ok=false;
    if(active==0){
      cc.clearGdo0Action();cc.standby();
      int err=cc.transmit(frame,32);
      ok=!err;radioState=ok?String("TX done / no ACK"):String("TX error ")+err;
    }else{
      rf.stopListening();ok=rf.write(frame,32);radioState=ok?"Peer ACK":"No ACK";
    }
    listenNow();hint(radioState);return ok;
  }
  // Optional external telemetry in BLM1 T frames. Never treat a packet as a control.
  float readings[2][5]={};
  uint32_t readAt[2][5]={};
  bool hasReading[2][5]={};
  int weatherLimit=30;
  void readSensor(int r,const String &msg,uint32_t now){
    const char *raw=msg.c_str();
    if(msg.length()<3 || raw[1]!='=')return;
    const char codes[]="THWEB";
    const char *id=strchr(codes,raw[0]);if(!id)return;
    int i=int(id-codes);
    char *end=nullptr;
    float v=strtof(raw+2,&end);
    if(end==raw+2 || *end || !isfinite(v))return;
    if(v<(i==0?-100.0f:0.0f) || v>(i==0?150.0f:i==1 || i==4?100.0f:1.e8f))return;
    readings[r][i]=v;hasReading[r][i]=true;readAt[r][i]=now;
    if(!r && !i && v>=weatherLimit)note("Peer temp high");
  }
  String readingLabel(int r,int i){
    const char *names[]={"Temperature","Humidity","Water","Energy","Battery"};
    const char *units[]={" C","%"," L"," kWh","%"};
    if(!hasReading[r][i])return String(names[i])+" --";
    if(millis()-readAt[r][i]>120000)return String(names[i])+" stale";
    return String(names[i])+" "+String(readings[r][i],1)+units[i];
  }
  // Manual comparison of up to 12 selected frequencies. No automatic sweep.
  int freqKey[12]={},peak[12]={},filled=0;
  bool compareView=false;int beforeGraphKHz=433920,beforeGraphChannel=76;
  void addPoint(int v){
    int key=family==1?khz:channel;
    int i=0;while(i<filled && freqKey[i]<key)i++;
    if(i<filled && freqKey[i]==key){if(v>peak[i])peak[i]=v;return;}
    if(filled==12){filled=0;i=0;}
    for(int j=filled;j>i;j--){freqKey[j]=freqKey[j-1];peak[j]=peak[j-1];}
    freqKey[i]=key;peak[i]=v;filled++;
  }
  void pollRadio(uint32_t now){
    if(active<0 || !listening)return;
    int r=active;
    if(page==SPIKES)return;
    bool ready=false;
    if(r)ready=rf.available();
    else{
      // CHANGE also catches sync. Wait for the fixed packet plus two status bytes.
      static uint32_t lastPoll=0;
      if(ccReady || now-lastPoll>=80){
        lastPoll=now;ccReady=false;
        int bytes=readModule(true,0xFB);
        if(bytes<0 || bytes==255){stopRadio();radioState="Check CC wiring";dirty=true;return;}
        if(bytes&128){cc.standby();listenNow();return;}
        ready=bytes>=34;
      }
    }
    if(ready){
      uint8_t frame[32]={};int err=0;
      if(!r){
        ccReady=false;err=cc.readData(frame,32);
        if(!err)receivedDb=(int)cc.getRSSI();
        if(!listenNow()){dirty=true;return;}
      }else rf.read(frame,32);
      if(!err && !memcmp(frame,"BLM1",4) && frame[5] && frame[5]<=26){
        String msg;
        for(int i=0;i<frame[5];i++){int b=frame[6+i];if(b<32 || b>126)return;msg+=char(b);}
        if(frame[4]=='H'){
          if(!r && page==PERIM && !beacon && msg==beatText()){
            if(missing)note("Link restored");
            missing=false;seenAt=now;beats++;dirty=true;
          }
          return;
        }
        if(frame[4]=='M')inbox[r]=msg;
        else if(frame[4]=='T'){peerData[r]=msg;readSensor(r,msg,now);}
        else if(frame[4]=='E')lastEvent[r]=msg;
        else return;
        packets[r]++;lastSeen[r]=now;radioState=String("RX ")+msg;dirty=true;
      }
    }
    if(page==GRAPH && now-sampleAt>=250){
      sampleAt=now;
      int v;
      if(r){
        v=rf.testRPD()?1:0;
        rf.stopListening();rf.startListening();
      }else{
        // Read live RSSI status, not a cached packet value. 26 MHz module.
        int raw=readModule(true,0xF4);
        if(raw<0){stopRadio();hint("CC read timeout");return;}
        v=int(int8_t(raw))/2-74;
      }
      addPoint(v);
      memmove(chart,chart+1,23*sizeof(int));chart[23]=v;
      if(chartN<24)chartN++;
      dirty=true;
    }
  }
  void liveGraph(){
    int w=ui.width(),bottom=ui.height()-24;
    text(5,20,tuning(),soft);
    String tag=active<0?radioState:!chartN?String("Sampling"):family==1?String("RSSI ~")+chart[23]+" dBm":String(chart[23]?"RPD above -64 dBm":"RPD below threshold");
    text(5,32,tag,fg);
    if(compareView){
      int step=(w-10)/12;
      int key=family==1?khz:channel;
      for(int i=0;i<filled;i++){
        int h=family==1?limit((peak[i]+120)*(bottom-56)/90,1,bottom-56):peak[i]?bottom-56:2;
        ui.fillRect(5+i*step,bottom-h,step-2,h,freqKey[i]==key?accent:soft);
      }
      text(5,44,"Peaks: low to high",fg);return;
    }
    for(int i=24-chartN;i<24;i++){
      int h=family==1?limit((chart[i]+120)*(bottom-46)/90,1,bottom-46):chart[i]?bottom-46:2;
      ui.fillRect(4+i*(w-8)/24,bottom-h,(w-8)/24-1,h,accent);
    }
  }
  String hexByte(uint8_t n){char b[3];snprintf(b,sizeof(b),"%02X",unsigned(n));return String(b);}
  String liveLabel(int k){
    int r=family-1;
    if(liveMode==0){
      if(k==0)return "Compose";
      if(k==1)return String("Draft: ")+radioText[r];
      if(k==2)return "Clear draft";
      if(k==3)return "Send text";
      return String("RX: ")+(inbox[r].length()?inbox[r]:String("No message"));
    }
    if(liveMode==1)return String("Sample ")+(k+1)+"  "+rangeHits[k]+"/"+rangeTotal[k]+" ACK";
    if(liveMode==2)return readingLabel(0,k);
    if(liveMode==3){
      if(!k)return tuning();
      if(k==1)return family==1?"Next band":"Next channel";
      if(k==2)return family==1?"Previous band":"Previous channel";
      if(k==3)return family==1?String("Step ")+steps[stepIndex]+" kHz":String("Step 1 MHz");
      return "Apply and save";
    }
    if(k==0)return String("Node ")+(r?"nRF24":"CC1101");
    if(k==1)return readingLabel(r,4);
    if(k==2)return String("Payload: ")+(peerData[r].length()?peerData[r]:String("None"));
    if(k==3)return packets[r]?String("Last RX ")+(millis()-lastSeen[r])/1000+"s":String("No peer packets");
    if(k==4)return "Send uptime";
    if(k==5)return String("RX count ")+packets[r];
    return !r && packets[0]?String("Last ")+receivedDb+" dBm":String("Event: ")+lastEvent[r];
  }
  void tuneBy(int d,bool preset){
    stopRadio();
    if(page!=GRAPH && family==2){memset(rangeHits,0,sizeof(rangeHits));memset(rangeTotal,0,sizeof(rangeTotal));}radioState="Click Apply to save";
    if(family==2){channel=2+(channel-2+d+79)%79;return;}
    if(preset){
      const int freq[]={315000,433920,868000,915000};
      if(d>0){for(int f:freq)if(f>khz){khz=f;return;}khz=freq[0];}
      else{for(int i=3;i>=0;i--)if(freq[i]<khz){khz=freq[i];return;}khz=freq[3];}
    }else{
      int f=khz+d*steps[stepIndex];if(validFreq(f))khz=f;else hint("Use band presets");
    }
  }
  void liveClick(int k){
    int r=family-1;
    if(liveMode==0){
      if(!k){row=col=layer=0;radioText[r].toCharArray(edit,sizeof(edit));go(MESSAGE);}
      if(k==1)hint(radioText[r]);
      if(k==2)radioText[r]="";
      if(k==3)sendFrame('M',radioText[r]);
      if(k==4)hint(inbox[r]);
    }else if(liveMode==1){
      if(!startRadio())return;
      rangeTotal[k]++;if(sendFrame('E',String("Range ")+(k+1)))rangeHits[k]++;
    }else if(liveMode==2){if(active<0)startRadio();else hint(hasReading[0][k]?readingLabel(0,k):String("Need sensor peer"));}
    else if(liveMode==3){
      if(k==1 || k==2)tuneBy(k==1?1:-1,true);
      else if(k==3 && !r)stepIndex=(stepIndex+1)%4;
      else if(k==4){
        if(startRadio())hint(storageOK && store.putInt(r?"chan":"khz",r?channel:khz)==4?"Applied and saved":"Applied RAM only");
      }else hint("L/R adjusts value");
    }else if(k==4)sendFrame('T',String("Uptime ")+millis()/1000+"s");
    else if(k==1)hint(readingLabel(r,4));
    else if(k==2)hint(peerData[r]);
    else startRadio();
  }
  struct Sprout {uint8_t food=75,joy=80,energy=90;uint32_t minutes=0;} pet;
  uint32_t petAt=0,petFrame=0,petAction=0;
  int petChoice=0;
  bool petChanged=false;
  // Garden desktop and independent, versioned preferences.
  template<class T> bool restoreBlock(const char *key,T &out){
    return storageOK && store.getBytesLength(key)==sizeof(T) &&
      store.getBytes(key,&out,sizeof(T))==sizeof(T);
  }
  template<class T> bool commitBlock(const char *key,T &data){
    T verify{};
    return storageOK && store.putBytes(key,&data,sizeof(T))==sizeof(T) &&
      restoreBlock(key,verify) && !memcmp(&verify,&data,sizeof(T));
  }
  struct NecBank{uint8_t addr[7][3],cmd[7][3],valid[7];} nec{};
  uint8_t draftIR[2]={};
  void editIR(int k){
    irKey=k;draftIR[0]=nec.addr[device][k];draftIR[1]=nec.cmd[device][k];go(NECEDIT);
  }
  void confirmIR(){
    if(sel[page]<2){sel[page]++;return;}
    NecBank next=nec;
    next.addr[device][irKey]=draftIR[0];next.cmd[device][irKey]=draftIR[1];
    next.valid[device]|=1<<irKey;
    if(storageOK && !commitBlock("nec2",next)){hint("Save failed");return;}
    nec=next;back();sel[REMOTE]=irKey;
    hint(storageOK?"Saved - click to send":"RAM only - click send");
  }
  void drawIR(){
    center(5,String("NEC / ")+remoteLabel(irKey),accent);
    for(int i=0;i<2;i++)box(4,23+25*i,ui.width()-8,21,
      String(i?"Cmd  ":"Addr ")+"0x"+hexByte(draftIR[i])+"  ("+int(draftIR[i])+")",sel[page]==i);
    box(4,74,ui.width()-8,20,"Save key",sel[page]==2);
    center(99,"L/R change   U/D row",fg);
    center(112,toast.length()?toast:String("Hold to cancel"),soft);
  }
  struct Garden{uint8_t preset=0,colors[5]={10,1,2,3,1},motion=2,wall=3,classic=0;} garden,preview;
  const uint16_t ink[12]={0x7e9f,0xfc98,0xbfff,0xffff,0xff30,0x216e,0x969f,0x4ff6,0xf975,0xfd26,0xbc7f,0xdff1};
  const char *paint[12]={"Day","Rose","Ice","White","Honey","Night","Lilac","Mint","Pink","Peach","Violet","Lime"};
  const char *sets[5]={"Cherry Blossom","Midnight Garden","Cyberpunk","Retro","Sunset"};
  uint32_t sceneryAt=0;
  struct Friends{Sprout stats[9];uint8_t chosen=0,names[9]={};} friends;
  const char *species[9]={"Sprout","Cat","Dog","Fox","Rabbit","Axolotl","Panda","Penguin","Dragon"};
  const char *nick[12]={"Pip","Miso","Biscuit","Maple","Mochi","Bubbles","Bao","Pebble","Ember","Luna","Bean","Kiwi"};
  const char *mood[9]={"Happy","Curious","Loyal","Clever","Bouncy","Dreamy","Calm","Brave","Fiery"};
  void loadGarden(){
    if(!restoreBlock("nec2",nec)){
      for(int i=0;i<7;i++){
        nec.valid[i]=savedKeys[i];
        for(int j=0;j<3;j++){nec.addr[i][j]=irBytes[i][0];nec.cmd[i][j]=irBytes[i][j+1];}
      }
    }
    if(!restoreBlock("garden1",garden) || garden.preset>4 || garden.wall>3 || garden.motion>3 || garden.classic>2)garden=Garden();
    for(auto c:garden.colors)if(c>=12)garden=Garden();
    if(!restoreBlock("pets1",friends) || friends.chosen>8){
      friends=Friends();friends.stats[0]=pet;
      for(int i=0;i<9;i++)friends.names[i]=i;
    }
    for(auto &n:friends.names)if(n>=12)n=0;
    pet=friends.stats[friends.chosen];
    if(!restoreBlock("arcade2",records))memset(records,0,sizeof(records));
  }
  void cyclePet(int step){
    friends.stats[friends.chosen]=pet;
    int n=(friends.chosen+step+9)%9;
    if(n==8 && records[0]<3 && !records[1] && !records[2]){
      hint("Dragon: win Lights");n=step>0?0:7;
    }
    friends.chosen=n;pet=friends.stats[n];petAction=0;petChanged=true;
  }
  void buddy(int ax,int ay,int scale,int t,bool nap){
    int id=friends.chosen;
    const uint16_t fur[]={0xff30,0xc55f,0xe4c8,0xfae3,0xfebc,0xfbd7,0xfffe,0x32d2,0x57d1};
    const char *ears[]={"...gg...g....""....gg.gg....""......g......",
      "..f.......f..""..ff.....ff..""..fff...fff..",
      "............."".dddd...dddd."".ddddfffdddd.",
      ".d.........d."".ff.......ff."".ffff...ffff.",
      "...ff...ff...""...fp...pf...""...ff...ff...",
      ".............""p...........p"".pp.......pp.",
      "..ddd...ddd.."".ddddd.ddddd."".ddddd.ddddd.",
      "......f......"".....fff.....""....fffff....",
      "..y...y...y..""..y..yyy..y..""..ff.yyy.ff.."};
    auto pixel=[&](int a,int b,uint16_t c){ui.fillRect(ax+(a-6)*scale,ay+b*scale,scale,scale,c);};
    for(int j=0;j<3;j++)for(int i=0;i<13;i++){
      char c=ears[id][13*j+i];if(c!='.')pixel(i,j,c=='g'?0x8ee7:c=='p'?0xfa59:c=='d'?0x2105:c=='y'?0xff30:fur[id]);
    }
    for(int j=3;j<12;j++){
      int edge=j==3||j==11?3:j==4||j==10?2:j==5||j==6?1:0;
      for(int i=edge;i<13-edge;i++){
        int a=abs(i-6);uint16_t c=fur[id];
        if((id==7 && a<4 && j>=5)||(id==3 && j>=8 && a>=10-j)||(id==2 && a<=2 && j>=8))c=0xffff;
        if((id==6 && abs(a-3)<=1 && j>=5 && j<=8)||(id==2 && a>=4 && j<8))c=0x2105;
        if(j==3||j==11||i==edge||i==12-edge)c=0x3187;
        if(j==8 && a==4)c=0xfb16;
        if(a==3 && (j==7 || (j==6 && !nap && t%21)))c=id==6?0xffff:0x1084;
        if(j==8 && a<=1)c=id==7?0xfc80:0x2105;
        pixel(i,j,c);
      }
    }
    for(int side:{-1,1}){
      for(int i=2;i<=3;i++)pixel(6+side*i,12,id==7?0xfd40:fur[id]);
      if(id==5)for(int j=4;j<=8;j+=2)pixel(6+6*side,j,0xf986);
    }
  }
  void landscape(Garden &g,int bottom){
    int w=ui.width(),height=bottom-17;
    int t=g.motion?(millis()/(320/g.motion))%100000:0;
    uint16_t sky=ink[g.colors[0]],bloomColor=ink[g.colors[1]];
    for(int j=0;j<height;j++)ui.drawFastHLine(0,17+j,w,tint(sky,70+30*j/height));
    if(g.wall==2)return;
    ui.fillCircle(w*2/3,28,7,0xffb6);
    for(int i=0;i<3;i++){
      int a=(i*69+t/3)%(w+30)-15,b=25+7*i;
      ui.fillRoundRect(a-9,b,20,4,2,0xdfff);ui.fillCircle(a,b,4,0xdfff);
    }
    ui.fillTriangle(0,bottom,35,bottom-16,w,bottom,0x4594);
    ui.fillTriangle(w/3,bottom,w-28,bottom-20,w,bottom,0x3c73);
    ui.fillRect(0,bottom-5,w,5,0x448e);
    for(int i=0;i<w;i+=5)ui.fillRect(i,bottom-6-(i+t/3)%3,2,4,0x9710);
    if(!g.wall)for(int side:{-1,1}){
      int trunk=side<0?16:w-17;
      ui.fillRect(trunk-3,32,6,bottom-34,0x6228);
      for(int a:{-1,1})for(int j=0;j<12;j++)ui.fillRect(trunk+a*j,42-j,3,3,0x6228);
      for(int j=0;j<9;j++){
        int a=trunk+(j%3-1)*10+(j/3%2)*3,b=28+(j/3)*4-4*(j%3==1);
        ui.fillCircle(a,b+2,8,tint(bloomColor,65));ui.fillCircle(a,b-1,7,tint(bloomColor,100));
        ui.fillRect(a-3,b-4,3,2,0xffff);
      }
    }
    for(int i=0;i<15;i++)ui.fillRect((i*37+t+i%3*(t/2))%w,18+(i*17+t)%(height-3),3,2,bloomColor);
    int span=w-72;
    buddy(36+abs(t%(2*span)-span),bottom-16+t/3%2,1,t+1,false);
  }
  void desktop(bool studio){
    Garden &g=studio?preview:garden;
    int w=ui.width(),h=ui.height(),cols=w>h?4:3,rows=12/cols;
    int baseY=studio?57:h-16-rows*19;
    statusBar();
    if(g.wall==3)nightSky(baseY,g);else landscape(g,baseY);
    text(5,20,clockText(true),ink[draftInk]);
    // Keep dark choices legible against the ink dock.
    uint16_t icon=tint(g.colors[2]==5?0x8c9f:ink[g.colors[2]],100);
    uint16_t caption=tint(g.colors[3]==5?0x8c9f:ink[g.colors[3]],100);
    uint16_t focus=tint(g.colors[4]==5?0x8c9f:ink[g.colors[4]],100);
    const uint8_t glyphs[12][7]={
      {62,65,28,34,8,0,8},{0,8,10,42,127,8,0},{8,20,8,0,28,28,28},
      {8,8,28,42,8,8,62},{34,85,8,8,20,20,34},{0,54,127,93,119,65,0},
      {99,38,28,24,52,98,65},{8,0,24,8,8,8,28},{28,42,85,42,28,8,24},
      {8,42,127,99,127,42,8},{54,127,127,62,28,8,0},{1,3,6,12,56,112,96}};
    ui.fillRect(0,baseY,w,h-baseY,0x1084);
    int k=sel[page];
    for(int i=0;i<(studio?3:12);i++){
      int a=i%cols*w/cols,b=baseY+i/cols*19;
      bool on=studio?i==0:i==k;
      ui.fillRoundRect(a+2,b+1,w/cols-4,18,draftStyle?1:4,on?focus:0x2149);
      for(int j=0;j<7;j++)for(int m=0;m<7;m++)if(glyphs[i][j]&(64>>m))
        ui.fillRect(a+w/cols/2-7+2*m,b+3+2*j,2,2,on?0x0000:icon);
    }
    if(!studio){center(h-11,toast.length()?toast:String(root[k]),caption);return;}
    text(w-31,baseY+6,String(k+1)+"/13",caption);
    const char *fields[]={"Preset","Sky","Blossom","Icons","Text","Focus","Motion","Scene","Home","Clock color","Icon style","Defaults","Save"};
    const char *speedNames[]={"Still","Slow","Normal","Fast"};
    const char *scenes[]={"Trees","Hills","Gradient","Moonrise"};
    String value=k==0?sets[g.preset]:k<=5?paint[g.colors[k-1]]:k==6?speedNames[g.motion]:
      k==7?scenes[g.wall]:k==8?layouts[g.classic]:k==9?paint[draftInk]:k==10?(draftStyle?"Square":"Round"):k==11?"Reset preview":"Apply changes";
    center(80,fields[k],caption);box(5,91,w-10,19,value,true);
    center(h-11,toast.length()?toast:String("U/D row  L/R change"),fg);
  }
  void studioChange(int d){
    int k=sel[page];
    if(!k){
      const uint8_t palettes[5][5]={{0,1,2,3,4},{5,6,6,2,7},{5,8,7,3,8},{7,4,11,11,9},{9,10,4,1,2}};
      preview.preset=(preview.preset+5+d)%5;
      memcpy(preview.colors,palettes[preview.preset],5);
    }else if(k<=5)preview.colors[k-1]=(preview.colors[k-1]+12+d)%12;
    else if(k==6)preview.motion=(preview.motion+4+d)%4;
    else if(k==7)preview.wall=(preview.wall+4+d)%4;
    else if(k==8)preview.classic=(preview.classic+3+d)%3;
    else if(k==9)draftInk=(draftInk+12+d)%12;
    else if(k==10)draftStyle^=1;
  }
  void studioClick(){
    if(sel[page]==11){preview=Garden();draftInk=3;draftStyle=0;hint("Preview reset");return;}
    if(sel[page]!=12){studioChange(1);return;}
    if(storageOK && !commitBlock("garden1",preview)){hint("Save failed");return;}
    garden=preview;tempGrid=false;nova.clockInk=draftInk;nova.icon=draftStyle;
    back();if(saveNova())hint("Theme saved");
  }

  // Bloom Nova. Layout remains in the original Garden blob.
  struct NovaOptions {
    uint8_t twelve=0,clockInk=3,alarm=0,hour=7,minute=0,wifi=1,autoJoin=1;
    uint8_t tv=0,ac=0,temp=24,fan=0,icon=0;
  } nova;
  struct SavedClimate{uint8_t protocol,temp,fan;} myCool[3]={};
  int draftInk=3,draftStyle=0;
  bool tempGrid=false,ringing=false;
  uint32_t clockFrame=0,ringAt=0;
  long lastAlarm=-1;
  int homeMode(){return tempGrid?2:garden.classic;}
  const char *layouts[3]={"Desktop","Classic","Grid"};
  bool saveNova(){
    if(commitBlock("nova1",nova))return true;
    hint("RAM only");return false;
  }
  void loadNova(){
    if(!restoreBlock("nova1",nova)||nova.tv>=tvCount||nova.ac>=acCount||nova.temp<18||nova.temp>30||
       nova.fan>3||nova.clockInk>=12||nova.hour>23||nova.minute>59||nova.icon>1)nova=NovaOptions();
  }
  void openStudio(){
    preview=garden;draftInk=nova.clockInk;draftStyle=nova.icon;go(STUDIO);
  }
  void pickerHome(){go(LAYOUT);sel[LAYOUT]=garden.classic;}
  void applyHome(int k){
    Garden g=garden;g.classic=k;
    if(storageOK && !commitBlock("garden1",g)){hint("Save failed");return;}
    garden=g;tempGrid=false;go(ROOT,false);sel[ROOT]=0;
    if(!storageOK)hint("Layout RAM only");
  }
  void bloomBoot(){
    int w=ui.width(),h=ui.height(),a=w/2,b=h/2-31;
    ui.fillScreen(0x1886);
    for(int j=0;j<6;j++){
      int xx=a+int(10*cos(j*1.0472)),yy=b+int(10*sin(j*1.0472));
      ui.fillCircle(xx,yy,7,j%2?0xffff:0xfcb9);
    }
    ui.fillCircle(a,b,4,0xfed9);
    center(b+23,"BLOOM",0xfcb9,3);center(h-13,"by: amo",0xffff);
    ui.fillRoundRect(a-46,b+56,92,4,2,0x39ec);
    if(opt.boot)push(ui.getBuffer());
    delay(450);cx=cy=0;
    for(int j=0;j<80;j++){
      cx+=analogRead(6);cy+=analogRead(7);delay(8);
      if(opt.boot && j%10==9){
        ui.fillRoundRect(a-46,b+56,(j+1)*92/80,4,2,0xfcb9);push(ui.getBuffer());
      }
    }
    cx/=80;cy/=80;waitRelease=true;
  }
  bool wallTime(struct tm &parts){
    time_t epoch=time(nullptr);
    if(epoch<1700000000)return false;
    epoch+=10800;return gmtime_r(&epoch,&parts)!=nullptr; // Qatar
  }
  String hm(int hour,int minute,bool compact=false){
    char s[16];snprintf(s,sizeof(s),"%02d:%02d%s",nova.twelve?(hour+11)%12+1:hour,minute,
      nova.twelve&&!compact?(hour>=12?" PM":" AM"):"");return String(s);
  }
  String clockText(bool compact=false){
    struct tm parts{};if(!wallTime(parts))return "--:--";
    return hm(parts.tm_hour,parts.tm_min,compact);
  }
  String today(){
    struct tm parts{};if(!wallTime(parts))return "Sync Wi-Fi";
    char d[18];strftime(d,sizeof(d),"%a, %b %d",&parts);return String(d);
  }
  void clockTick(uint32_t now){
    if(now-clockFrame<500)return;
    clockFrame=now;
    if(page==ROOT||page==CLOCKAPP||page==GUARD||page==IRLOG)dirty=true;
    if(ringing && now-ringAt>30000){ringing=false;dirty=true;}
    struct tm t{};
    if(nova.alarm && wallTime(t) && nova.hour==t.tm_hour && nova.minute==t.tm_min){
      long day=t.tm_year*400L+t.tm_yday;
      if(day!=lastAlarm){lastAlarm=day;ringAt=now;ringing=true;asleep=false;idleAt=now;dirty=true;note("Alarm");}
    }
    if(ringing)dirty=true;
  }
  void alarmBanner(){
    if(!ringing)return;
    ui.fillRect(0,0,ui.width(),17,(millis()/500)%2?0xb08e:0x3011);
    center(5,"ALARM - click",0xffff);
  }
  void clockChange(int k,int step){
    if(k==0)nova.twelve^=1;
    if(k==1)nova.alarm^=1;
    if(k==2)nova.hour=(nova.hour+24+step)%24;
    if(k==3)nova.minute=(nova.minute+60+step)%60;
    if(k<=3){novaDirty=true;novaAt=millis();}
  }
  uint32_t novaAt=0;bool novaDirty=false;
  void clockClick(int k){
    if(k<=3)clockChange(k,1);
    if(k==4)go(STOPWATCH);
    if(k==5)go(COUNTDOWN);
    if(k==6){
      if(phase!=3){hint("Join Wi-Fi first");return;}
      configTime(0,0,"time.cloudflare.com","pool.ntp.org");hint("Sync requested");
    }
  }
  void nightSky(int bottom,Garden &garden){
    int w=ui.width(),t=garden.motion?(millis()/(320/garden.motion))%60000:0;
    uint16_t sunset=ink[garden.colors[1]],haze=ink[garden.colors[0]];
    for(int j=16;j<bottom;j++){
      int f=(j-16)*100/(bottom-16);
      uint16_t dest=f<52?haze:sunset;
      uint16_t start=f<52?0x1886:haze;
      int mix=f<52?f*100/52:(f-52)*100/48;
      int r=((start>>11)*(100-mix)+(dest>>11)*mix)/100;
      int g=(((start>>5)&63)*(100-mix)+((dest>>5)&63)*mix)/100;
      int b=((start&31)*(100-mix)+(dest&31)*mix)/100;
      ui.drawFastHLine(0,j,w,tint((r<<11)|(g<<5)|b,100));
    }
    for(int i=0;i<29;i++){
      int u=(i*47+t/5)%w,v=18+i*37%(bottom-24);
      ui.drawPixel(u,v,(t/4+i)%6?0xffde:0xb4bb);
    }
    int my=bottom>65?bottom-25:34;
    ui.fillCircle(w-28,my,16,0xfd78);ui.fillCircle(w-28,my,14,0xff3b);
    for(int layer=0;layer<3;layer++)for(int i=0;i<w;i+=2){
      int q=i+layer*37;
      int y0=bottom-17+layer*7+int(6*sin(q*.082)+4*sin(q*.185))+(q*17%5);
      if(y0<bottom)ui.fillRect(i,y0,2,bottom-y0,layer==0?0x9133:layer==1?0x50ce:0x1886);
    }
    buddy(12+abs(t%(2*(w-24))-(w-24)),bottom-13,1,t+1,false);
  }
  void tileIcon(int id,int a,int b,int size,bool on,bool grid){
    static const uint8_t bits[16][7]={
      {62,65,28,34,8,0,8},{0,1,1,5,21,85,85},{127,65,65,65,127,0,62},{65,34,20,8,8,20,34},
      {8,42,42,107,42,42,127},{0,62,127,93,119,65,0},{99,38,28,24,52,98,65},{42,127,99,99,99,127,42},
      {28,42,85,42,28,8,24},{8,42,127,99,127,42,8},{65,99,127,127,85,127,62},{62,34,62,34,62,34,62},
      {62,73,73,79,65,65,62},{127,65,73,93,73,34,8},{65,34,28,107,127,20,34},{119,119,119,0,119,119,119}};
    uint16_t focus=grid?0x4eff:ink[garden.colors[4]];
    ui.fillRoundRect(a-size/2,b-size/2,size,size,nova.icon?1:4,on?focus:grid?0x192c:0x410c);
    int sc=size>=28?3:2;
    for(int j=0;j<7;j++)for(int i=0;i<7;i++)if(bits[id][j]&(64>>i))
      ui.fillRect(a-sc*7/2+i*sc,b-sc*7/2+j*sc,sc,sc,on?(garden.colors[4]==5&&!grid?0xffff:0x1886):ink[garden.colors[2]]);
  }
  int dockShift=0;
  void launcher(){
    int w=ui.width(),h=ui.height(),k=sel[ROOT];bool grid=homeMode()==2;
    ui.fillScreen(grid?0x0865:0x1886);
    text(4,4,"BLOOM",grid?0x4eff:0xfcb9);
    text(w-62,4,grid?clockText(true):phase==3?String(signalDb)+"dBm":String("Off"),0xffff);
    int bars=phase==3?limit((signalDb+100)/12,1,4):0;
    for(int i=0;i<4;i++)ui.fillRect(w-19+4*i,10-2*i,3,2+2*i,i<bars?0xffff:0x418c);
    if(grid){
      int step=(h-30)/4;
      for(int i=0;i<16;i++)tileIcon(i,(2*(i%4)+1)*w/8,16+step*(i/4)+step/2,limit(step-3,18,27),i==k,true);
    }else{
      int bottom=h-46;
      if(garden.wall==3)nightSky(bottom,garden);else landscape(garden,bottom);
      uint16_t color=ink[nova.clockInk];
      text(7,24,clockText(true),0x1886,2);text(6,23,clockText(true),color,2);
      struct tm tmv{};if(nova.twelve && wallTime(tmv))text(68,30,tmv.tm_hour>=12?"PM":"AM",color);
      text(7,45,today(),0x1886);text(6,44,today(),color);
      for(int i=-2;i<=2;i++)tileIcon((k+i+16)%16,w/2+i*(w/5)+dockShift,bottom+15,i?20:28,!i,false);
      if(dockShift)dockShift/=2;
    }
    center(h-11,toast.length()?toast:grid?String(k==15?(tempGrid?"Return":"Home layout"):root[k]):String("< ")+root[k]+" >",grid?0x4eff:ink[garden.colors[3]]);
  }
  int levelDb(int v){return v>=-50?0:v>=-67?1:v>=-75?2:v>=-85?3:4;}
  String quality(int v){
    const char *words[]={"Excellent","Good","Fair","Weak","Very poor"};
    return String(v)+" dBm "+words[levelDb(v)];
  }
  uint16_t dbColor(int v){
    const uint16_t cols[]={0x07e0,0xaff0,0xffe0,0xfc20,0xf986};return cols[levelDb(v)];
  }
  void signalChart(){
    int w=ui.width(),h=ui.height(),bottom=h-23;
    ui.fillScreen(0x1085);statusBar();
    center(22,phase==3?quality(signalDb):String("Offline"),phase==3?dbColor(signalDb):soft);
    for(int i=0;i<=3;i++){
      int v=-40-i*20,yy=37+(bottom-37)*i/3;
      text(1,yy-3,String(v),soft);ui.drawFastHLine(27,yy,w-29,0x320d);
    }
    for(int i=0;i<72;i++){
      int v=history[(head+i)%72];if(!v)continue;
      int yy=bottom-limit(v+100,0,60)*(bottom-37)/60;
      int xx=27+(w-30)*i/71;
      ui.drawFastVLine(xx,yy,bottom-yy+1,tint(dbColor(v),48));ui.fillRect(xx,yy,2,2,dbColor(v));
    }
    center(h-11,"72 samples   newest >",fg);
  }
  // Guardian observes the local AP and accepts owner-provided router rows over USB.
  struct Known { uint8_t mac[16][6]={};uint8_t used=0; } known;
  struct Visitor{uint8_t mac[6];char ip[16],name[24];} visitors[16]={};
  int seen=0,visitor=0;uint32_t guardianAt=0;
  char lineIn[80]={};int linePos=0;
  int trustIndex(uint8_t *mac){
    for(int i=0;i<known.used;i++)if(!memcmp(known.mac[i],mac,6))return i;
    return -1;
  }
  void addVisitor(uint8_t *mac,const char *ip,const char *name){
    int i=0;while(i<seen && memcmp(visitors[i].mac,mac,6))i++;
    if(i==16){hint("List full");return;}
    if(i==seen){
      seen++;memcpy(visitors[i].mac,mac,6);
      if(trustIndex(mac)<0){hint("New device spotted");note(String("New ")+name);}
    }
    snprintf(visitors[i].ip,16,"%s",ip);snprintf(visitors[i].name,24,"%s",name);
  }
  void observe(uint32_t now){
    if(route && now-guardianAt>=2000){
      guardianAt=now;wifi_sta_list_t peers{};
      if(esp_wifi_ap_get_sta_list(&peers)==ESP_OK)
        for(int i=0;i<peers.num;i++)addVisitor(peers.sta[i].mac,"--","Bloom hotspot");
    }
    if(page!=GUARD){linePos=0;return;}
    for(int j=0;j<96 && Serial.available();j++){
      char ch=Serial.read();
      if(ch=='\r')continue;
      if(ch!='\n'){if(linePos<79)lineIn[linePos++]=ch;continue;}
      lineIn[linePos]=0;linePos=0;
      unsigned m[6];uint8_t mac[6];char ip[16]={},name[24]={};
      if(sscanf(lineIn,"%2x:%2x:%2x:%2x:%2x:%2x %15s %23[^\r\n]",m,m+1,m+2,m+3,m+4,m+5,ip,name)==8){
        for(int i=0;i<6;i++)mac[i]=m[i];
        addVisitor(mac,ip,name);dirty=true;
      }else hint("Check USB row");
    }
  }
  void trustDevice(){
    if(!seen)return;
    auto *m=visitors[visitor].mac;
    int i=trustIndex(m);
    if(i>=0){known.used--;if(i!=known.used)memcpy(known.mac[i],known.mac[known.used],6);}
    else if(known.used<16)memcpy(known.mac[known.used++],m,6);
    else{hint("Trust list full");return;}
    if(!commitBlock("known1",known))hint("Trust RAM only");
  }
  void deviceList(){
    center(4,String("Seen ")+(seen?visitor+1:0)+"/"+seen,accent);
    if(seen){
      Visitor &v=visitors[visitor];char buf[20];
      snprintf(buf,sizeof(buf),"%02X:%02X:%02X:%02X:%02X:%02X",v.mac[0],v.mac[1],v.mac[2],v.mac[3],v.mac[4],v.mac[5]);
      center(24,v.name,fg);center(40,v.ip,soft);center(56,buf,fg);
      bool ok=trustIndex(v.mac)>=0;
      center(72,ok?"Trusted":"Unrecognized",ok?0x7fe0:0xff30);
      box(5,88,ui.width()-10,19,ok?"Remove trust":"Mark trusted",true);
    }else{center(39,"No entries yet",fg);center(62,"Hotspot or USB list",soft);}
    center(ui.height()-12,toast.length()?toast:String("L/R browse  Hold back"),soft);
  }
  String gatewayResult="Ping router";
#if defined(BLOOM_PING)
  // Single destination only, the connected station's default gateway.
  esp_ping_handle_t routerTest=nullptr;
  bool pingReady=false;
  uint32_t pingTimes[5]={};
  int pingCount=0;
  uint32_t pingJoined=0;
  static void pingOk(esp_ping_handle_t handle,void *arg){
    auto *self=static_cast<BloomApp*>(arg);
    uint32_t ms=0;
    if(self->pingCount<5 && esp_ping_get_profile(handle,ESP_PING_PROF_TIMEGAP,&ms,sizeof(ms))==ESP_OK)
      self->pingTimes[self->pingCount++]=ms;
  }
  static void pingEnd(esp_ping_handle_t,void *arg){
    auto *self=static_cast<BloomApp*>(arg);
    __atomic_store_n(&self->pingReady,true,__ATOMIC_RELEASE);
  }
  void gatewayPing(){
    if(routerTest){hint("Ping in progress");return;}
    if(phase!=3){hint("Offline");return;}
    esp_ping_config_t cfg=ESP_PING_DEFAULT_CONFIG();
    String gateway=WiFi.gatewayIP().toString();
    if(gateway=="0.0.0.0" || !ipaddr_aton(gateway.c_str(),&cfg.target_addr)){hint("No gateway");return;}
    cfg.count=5;cfg.interval_ms=450;cfg.timeout_ms=400;
    esp_ping_callbacks_t cb={};cb.cb_args=this;cb.on_ping_success=pingOk;cb.on_ping_end=pingEnd;
    pingCount=0;pingJoined=connectedAt;
    __atomic_store_n(&pingReady,false,__ATOMIC_RELEASE);
    if(esp_ping_new_session(&cfg,&cb,&routerTest)!=ESP_OK){routerTest=nullptr;hint("Ping unavailable");return;}
    if(esp_ping_start(routerTest)!=ESP_OK){esp_ping_delete_session(routerTest);routerTest=nullptr;hint("Ping failed");return;}
    gatewayResult="Pinging router...";speedText=gatewayResult;
  }
  void pingPoll(){
    if(!routerTest || !__atomic_load_n(&pingReady,__ATOMIC_ACQUIRE))return;
    esp_ping_stop(routerTest);esp_ping_delete_session(routerTest);routerTest=nullptr;
    if(phase!=3 || connectedAt!=pingJoined){gatewayResult="Ping router";return;}
    uint32_t total=0;
    for(int i=0;i<pingCount;i++)total+=pingTimes[i];
    gatewayResult=pingCount?String("GW ")+((total+pingCount/2)/pingCount)+"ms "+pingCount+"/5":String("No gateway replies");
    if(page==SPEED){speedText=gatewayResult;hint(speedText);}
  }
#else
  void gatewayPing(){hint("Ping unavailable");}
  void pingPoll(){}
#endif
  int rtt=-1,jitterMs=-1;
  void latencyTest(){
    if(phase!=3){hint("Join Wi-Fi first");return;}
#if CONFIG_MBEDTLS_CERTIFICATE_BUNDLE
    if(time(nullptr)<1700000000){hint("Wait for clock sync");return;}
    stopSpeed();rtt=jitterMs=-1;
    esp_http_client_config_t cfg={};
    cfg.url="https://speed.cloudflare.com/__down?bytes=1";cfg.crt_bundle_attach=esp_crt_bundle_attach;
    cfg.timeout_ms=3500;cfg.disable_auto_redirect=true;
    auto h=esp_http_client_init(&cfg);if(!h){hint("No TLS memory");return;}
    int prev=0,total=0,diff=0,done=0;
    for(int i=0;i<6;i++){
      speedText=String("HTTPS ")+(i+1)+"/6";draw();
      char c;uint32_t t=millis();
      if(esp_http_client_open(h,0)!=ESP_OK || esp_http_client_fetch_headers(h)<0 ||
         esp_http_client_get_status_code(h)!=200 || esp_http_client_read(h,&c,1)!=1)break;
      int dt=millis()-t;
      if(i){total+=dt;if(i>1)diff+=abs(dt-prev);prev=dt;done++;}
      int drained=0;esp_http_client_flush_response(h,&drained);
    }
    esp_http_client_close(h);esp_http_client_cleanup(h);
    if(done==5){rtt=total/5;jitterMs=diff/4;speedText=String("HTTPS ")+rtt+" ms";}
    else speedText="Incomplete HTTPS";
    idleAt=millis();waitRelease=true;hint(speedText);
#else
    hint("TLS bundle needed");
#endif
  }
  void guardClick(int k){
    if(!k){
      if(finding){hint("Wait for Wi-Fi");return;}
      if(nova.wifi){disconnectLink();WiFi.mode(WIFI_OFF);nova.wifi=0;}
      else{WiFi.mode(WIFI_STA);nova.wifi=1;}
      saveNova();
    }
    if(k==1){nova.autoJoin^=1;saveNova();}
    if(k==2)go(AUDIT);
    if(k==3)go(PLOT);
    if(k==4)go(DEVICES);
    if(k==5)go(LOGS);
    if(k==6){visitor=seen=0;memset(visitors,0,sizeof(visitors));hint("Seen list cleared");}
    if(k==7)go(FORGET);
  }
  // Values are LSB-oriented Arduino-IRremote commands. 0xff means unsupported.
  // Reference: Manuals+ IRDB brand profiles, Flipper-IRDB, B7500 LIRC capture.
  enum TvFormat {TNEC,TSAMS,TSONY,TRC5,TPANA,TSHARP,TJVC,TRC6,TMITS,TPIONEER};
  struct TvProfile {const char *name;TvFormat fmt;uint16_t addr;uint8_t cmd[8];};
  static constexpr int tvCount=33,acCount=9;
  const TvProfile tvSet[tvCount]={
    {"LG",TNEC,4,{8,2,3,9,11,196,197,206}},
    {"Samsung",TSAMS,7,{2,7,11,15,1,153,152,233}},
    {"Sony",TSONY,1,{21,18,19,20,37,46,47,255}},
    {"Philips RC5",TRC5,0,{12,16,17,13,56,63,61,255}},
    {"TCL 32S327",TNEC,0xc7ea,{23,15,16,32,255,24,22,33}},
    {"Hisense B7500",TNEC,0xbf00,{13,68,67,14,18,255,255,255}},
    {"Panasonic",TPANA,8,{61,32,33,50,5,62,63,176}},
    {"Akai",TNEC,8,{5,0,1,11,255,255,255,255}},
    {"AOC",TNEC,0xbd00,{1,12,16,4,255,255,255,255}},
    {"Changhong",TNEC,64,{18,26,30,16,255,126,127,56}},
    {"Dynex",TNEC,0x0586,{15,12,13,14,255,158,159,255}},
    {"Element",TNEC,0x7d02,{70,12,25,76,255,255,255,255}},
    {"Haier",TNEC,4,{8,2,3,9,255,42,37,129}},
    {"Hisense alt",TNEC,4,{8,2,3,9,255,42,37,129}},
    {"Hitachi",TNEC,80,{23,18,21,11,255,62,63,255}},
    {"Insignia",TNEC,0x0586,{15,12,13,14,255,158,159,255}},
    {"JVC",TJVC,3,{23,30,31,28,255,29,26,255}},
    {"JVC alt",TSAMS,7,{2,7,11,15,255,255,255,255}},
    {"Magnavox",TRC5,0,{12,16,17,13,255,255,255,255}},
    {"Mitsubishi",TMITS,71,{2,34,42,50,255,255,255,255}},
    {"Onn Roku",TNEC,0xc7ea,{23,15,16,32,255,24,22,33}},
    {"Philips RC6",TRC6,0,{12,16,17,13,255,255,255,255}},
    {"Pioneer",TPIONEER,170,{28,10,11,73,255,26,27,255}},
    {"RCA",TNEC,160,{95,64,93,28,255,255,255,255}},
    {"Roku TV",TNEC,0xc7ea,{23,15,16,32,255,24,22,33}},
    {"Sanyo",TNEC,56,{18,14,15,24,255,255,255,255}},
    {"Sceptre",TSONY,1,{21,18,19,20,255,46,47,255}},
    {"Sharp",TSHARP,1,{22,20,21,23,255,255,255,255}},
    {"Skyworth",TSAMS,14,{12,20,21,13,255,255,255,255}},
    {"Toshiba",TNEC,64,{18,26,30,16,255,126,127,56}},
    {"Toshiba RC5",TRC5,1,{12,16,17,13,255,255,255,255}},
    {"Vizio",TNEC,4,{8,2,3,9,255,42,37,129}},
    {"Westinghouse",TSONY,1,{21,18,19,20,255,46,47,255}}
  };
  const char *tvKey[8]={"Power","Volume +","Volume -","Mute","Input","Power on","Standby","Input 1"};
  const char *tvProto[10]={"NEC","Samsung","Sony","RC5","Kaseikyo","Sharp","JVC","RC6","Mitsubishi","Pioneer"};
  const char *acSet[acCount]={"TCL112","Goodweather 48","Gree YAW1F","Midea 48","LG 28","Daikin 280","Mitsubishi 144","Panasonic 216","Samsung 168"};
  const char *fanName[4]={"Auto","Low","Med","High"};
  String irLog[6];
  void logIR(String msg){
    for(int i=5;i>0;i--)irLog[i]=irLog[i-1];
    irLog[0]=msg;hint("Sent / no feedback");
  }
  void sendTV(int j){
    const TvProfile &p=tvSet[nova.tv];
    uint8_t c=p.cmd[j];uint16_t a=p.addr;
    if(c==255){hint("No code in profile");return;}
    switch(p.fmt){
      case TNEC:IrSender.sendNEC(a,c,0);break;
      case TSAMS:IrSender.sendSamsung(a,c,0);break;
      case TSONY:IrSender.sendSony(a,c,2,12);break;
      case TRC5:IrSender.sendRC5(a,c,0);break;
      case TPANA:IrSender.sendPanasonic(a,c,0);break;
      case TSHARP:IrSender.sendSharp(a,c,0);break;
      case TJVC:IrSender.sendJVC(a,c,0);break;
      case TRC6:IrSender.sendRC6(a,c,0);break;
      case TMITS:{
        uint16_t train[33];uint16_t v=a|(uint16_t(c)<<8);
        for(int i=0;i<16;i++){train[i*2]=300;train[i*2+1]=(v&(1<<i))?2100:900;}
        train[32]=300;IrSender.sendRaw(train,33,33);break;
      }
      case TPIONEER:{
        uint16_t train[67]={8500,4250};
        uint32_t v=a|((a^255U)<<8)|(uint32_t(c)<<16)|(uint32_t(c^255)<<24);
        for(int i=0;i<32;i++){train[2+i*2]=532;train[3+i*2]=(v&(1UL<<i))?1596:532;}
        train[66]=532;IrSender.sendRaw(train,67,40);break;
      }
    }
    logIR(String(p.name)+" "+tvProto[p.fmt]+" "+tvKey[j]);
  }
  // Frame parameters cross-checked against IRremoteESP8266 protocol descriptions.
  // Build one contiguous mark/space train per press. All AC profiles are cooling.
  uint8_t bitFlip8(uint8_t v){
    uint8_t a=0;for(int i=0;i<8;i++){a=(a<<1)|(v&1);v>>=1;}return a;
  }
  uint8_t sumBytes(uint8_t *p,int n){uint8_t s=0;while(n--)s+=*p++;return s;}
  void sendClimate(bool on){
    uint16_t raw[600];int used=0;
    auto pairPulse=[&](int a,int b){raw[used++]=a;raw[used++]=b;};
    auto bits=[&](uint32_t value,int n,int pulse,int zero,int one,bool msb=false){
      for(int i=0;i<n;i++)pairPulse(pulse,(value>>(msb?n-1-i:i))&1?one:zero);
    };
    int f=nova.fan,t=nova.temp;
    uint8_t data[35]={};
    switch(nova.ac){
      case 0:{
        const int fan[]={0,2,3,5};
        data[0]=0x23;data[1]=0xcb;data[2]=0x26;data[3]=1;data[5]=on?4:0;
        data[6]=3;data[7]=31-t;data[8]=0x40|fan[f];data[12]=0x80;data[13]=sumBytes(data,13);
        pairPulse(3000,1650);for(int i=0;i<14;i++)bits(data[i],8,500,325,1050);raw[used++]=500;break;
      }
      case 1:{
        data[3]=(on?2:0)|8|((f?4-f:0)<<5);data[4]=32+t-16;data[5]=0xd5;
        pairPulse(6820,6820);
        for(int i=0;i<6;i++){bits(data[i],8,580,1860,580);bits(data[i]^255,8,580,1860,580);}
        pairPulse(580,6820);raw[used++]=580;break;
      }
      case 2:{
        data[0]=1|(on?8:0)|(f<<4);data[1]=t-16;data[2]=on?0x60:0x20;data[3]=0x50;data[5]=0x20;
        data[7]=((10+(data[0]&15)+data[1]+2)&15)<<4;
        pairPulse(9000,4500);
        for(int i=0;i<8;i++){
          if(i==4){bits(2,3,620,540,1600);pairPulse(620,19980);}
          bits(data[i],8,620,540,1600);
        }
        raw[used++]=620;break;
      }
      case 3:{
        data[0]=0xa1;data[1]=(on?128:0)|(f<<3);data[2]=0x40|(t-17);data[3]=data[4]=255;
        uint8_t check=0;for(int i=0;i<5;i++)check-=bitFlip8(data[i]);data[5]=bitFlip8(check);
        for(int inv:{0,255}){
          pairPulse(4480,4480);for(int i=0;i<6;i++)bits(data[i]^inv,8,560,560,1680,true);
          if(!inv)pairPulse(560,5600);
        }
        raw[used++]=560;break;
      }
      case 4:{
        const int fan[]={5,0,2,4};
        uint32_t value=on?(0x8800000UL|((t-15)<<8)|(fan[f]<<4)|((t-15+fan[f])&15)):0x88c0051UL;
        pairPulse(8500,4250);bits(value,28,550,550,1600,true);raw[used++]=550;break;
      }
      case 5:{
        const int fan[]={10,3,5,7};
        for(int i:{0,8,16}){data[i]=17;data[i+1]=218;data[i+2]=39;}
        data[4]=197;data[12]=66;data[21]=on?0x39:0x38;data[22]=t*2;
        data[24]=fan[f]<<4;data[27]=6;data[28]=96;data[31]=192;
        bits(0,5,428,428,1280);
        for(int i:{0,8,16}){
          int n=i==16?19:8;data[i+n-1]=sumBytes(data+i,n-1);
          pairPulse(428,29428);pairPulse(3650,1623);
          for(int j=0;j<n;j++)bits(data[i+j],8,428,428,1280);
        }
        raw[used++]=428;break;
      }
      case 6:{
        const int fan[]={128,1,2,3};
        data[0]=35;data[1]=203;data[2]=38;data[3]=1;data[5]=on?32:0;
        data[6]=24;data[7]=t-16;data[8]=54;data[9]=64|fan[f];data[10]=103;
        data[17]=sumBytes(data,17);
        for(int i=0;i<2;i++){
          pairPulse(3400,1750);for(int j=0;j<18;j++)bits(data[j],8,450,420,1300);
          if(!i)pairPulse(440,15500);
        }
        raw[used++]=440;break;
      }
      case 7:{
        const int fan[]={10,4,5,6};
        data[0]=data[8]=2;data[1]=data[9]=32;data[2]=data[10]=224;data[3]=data[11]=4;
        data[7]=6;data[13]=on?49:48;data[14]=t*2;data[15]=128;
        data[16]=(fan[f]<<4)|15;data[17]=13;data[19]=14;data[20]=224;data[23]=129;
        data[26]=244+sumBytes(data,26);
        for(int j=0;j<27;j++){
          if(j==8)pairPulse(432,10000);
          if(!j || j==8)pairPulse(3456,1728);
          bits(data[j],8,432,432,1296);
        }
        raw[used++]=432;break;
      }
      case 8:{
        const int fan[]={0,2,4,5};
        data[0]=data[1]=2;data[6]=on?240:192;data[7]=data[14]=1;
        data[8]=data[15]=2;data[16]=112;data[17]=113;data[18]=(t-16)<<4;
        data[19]=17|(fan[f]<<1);data[20]=on?240:192;
        pairPulse(690,17844);
        for(int j:{0,7,14}){
          int n=0;
          for(int i=0;i<7;i++)for(int b=0;b<8;b++)n+=(data[j+i]>>b)&1;
          data[j+1]|=(255-n)<<4;data[j+2]|=(255-n)>>4;
          pairPulse(3086,8864);
          for(int i=0;i<7;i++)bits(data[j+i],8,586,436,1432);
          if(j<14)pairPulse(586,2886);
        }
        raw[used++]=586;break;
      }
    }
    if(used)IrSender.sendRaw(raw,used,38);
    logIR(String(acSet[nova.ac])+(on?String(" ")+t+"C":String(" off")));
  }
  void presetStep(int k,int d){
    if(page==TVAPP && !k)nova.tv=(nova.tv+tvCount+d)%tvCount;
    else if(page==ACAPP && k==0)nova.ac=(nova.ac+acCount+d)%acCount;
    else if(page==ACAPP && k==1)nova.temp=18+(nova.temp-18+13+d)%13;
    else if(page==ACAPP && k==2)nova.fan=(nova.fan+4+d)%4;
    else return;
    novaDirty=true;novaAt=millis();
  }
  // Original arcade additions. Render directly to the existing canvas.
  const char *plusNames[5]={"Vault Run","Dusk Rally","Gem Drop","Orbit Guard","Lantern Maze"};
  int plusId=0,stageN=0,lifeN=0,roundN=0,plusScore=0,plusBest[5]={};
  uint32_t frameN=0,hitN=0,shotN=0;
  int stepsN=0;
  float locX=1.5f,locY=1.5f,angleN=0;
  int ammoN=0;
  struct Orb {float x,y;int type;};
  Orb objects[10];
  const char *mazes[3][11]={
   {"###########","#.........#","#.###.###.#","#...#...#.#","###.###.#.#","#...#.....#","#.###.###.#","#...#.#...#","#.#...#.#.#","#.........#","###########"},
   {"###########","#.....#...#","###.#.#.#.#","#...#...#.#","#.#####.#.#","#.....#...#","#.###.###.#","#.#...#...#","#.#.###.#.#","#.......#.#","###########"},
   {"###########","#...#.....#","#.#.#.###.#","#.#...#...#","#.###.#.###","#...#.#...#","###.#.###.#","#...#.....#","#.#####.#.#","#.........#","###########"}};
  bool blocked(float a,float b){
    return a<1 || b<1 || a>=10 || b>=10 || mazes[roundN][int(b)][int(a)]=='#';
  }
  bool clearPath(float a,float b){
    for(int i=1;i<40;i++)if(blocked(locX+(a-locX)*i/40,locY+(b-locY)*i/40))return false;
    return true;
  }
  void loadVault(){
    locX=locY=1.5f;angleN=0;ammoN=14;lifeN=5;
    int cells[]={33,13,59,99,91,53,15,75,31,19};
    for(int i=0;i<10;i++){
      int n=cells[(i+roundN*3)%10];
      objects[i]={n%10+.5f,n/10+.5f,plusId==4?(i<5?4:0):i<5?1:i<8?2:3};
    }
    // The exit occupies the far corner.
    for(auto &o:objects)if(o.x>9 && o.y>9){o.x=7.5f;o.y=9.5f;}
  }
  int leftVault(){
    int n=0;for(auto &o:objects)if(o.type==1 || o.type==4)n++;return n;
  }
  void finishPlus(bool win=false){
    stageN=win?3:2;
    if(plusScore>plusBest[plusId]){
      plusBest[plusId]=plusScore;
      if(!commitBlock("plus1",plusBest))hint("Best in RAM only");
    }
  }
  void vaultShot(){
    if(plusId==4)return;
    float bestD=20;int target=-1;
    for(int i=0;i<10;i++){
      Orb &o=objects[i];if(o.type!=1)continue;
      float dx=o.x-locX,dy=o.y-locY,front=dx*cosf(angleN)+dy*sinf(angleN);
      if(front>0 && front<bestD && fabsf(dy*cosf(angleN)-dx*sinf(angleN))<0.36f && clearPath(o.x,o.y)){
        target=i;bestD=front;
      }
    }
    if(ammoN || bestD<1.1f){
      if(ammoN)ammoN--;shotN=millis();
      if(target>=0){objects[target].type=0;plusScore+=100;}
    }else hint("Move close to hit");
  }
  void walkVault(uint32_t now){
    if(dir==1 || dir==-1)angleN+=dir*.115f;
    if(abs(dir)==2){
      float step=dir<0?.115f:-.085f;
      float a=locX+step*cosf(angleN),b=locY+step*sinf(angleN);
      if(!blocked(a+(a>locX?.13f:-.13f),locY))locX=a;
      if(!blocked(locX,b+(b>locY?.13f:-.13f)))locY=b;
    }
    for(auto &o:objects){
      if(!o.type)continue;
      float dx=locX-o.x,dy=locY-o.y,d=sqrtf(dx*dx+dy*dy);
      if(o.type==1){
        if(d<.58f && now-hitN>1250){hitN=now;if(--lifeN<=0){finishPlus();return;}}
        else if(d>.46f && d<5 && clearPath(o.x,o.y)){
          float v=(.018f+roundN*.006f)/d;
          if(!blocked(o.x+v*dx,o.y+v*dy)){o.x+=v*dx;o.y+=v*dy;}
        }
      }else if(d<.55f){
        if(o.type==2)ammoN+=5;
        if(o.type==3)lifeN=limit(lifeN+2,1,7);
        plusScore+=o.type==4?100:20;o.type=0;
      }
    }
    if(locX>9 && locY>9 && !leftVault()){
      plusScore+=250;
      if(roundN==2)finishPlus(true);else{roundN++;loadVault();}
    }
  }
  void vaultDraw(){
    int w=ui.width(),h=ui.height(),cy=h/2;
    float ca=cosf(angleN),sa=sinf(angleN),depth[80];
    ui.fillScreen(0x1065);ui.fillRect(0,cy,w,h-cy,0x2988);
    for(int j=0;j<w;j+=2){
      float spread=(j-w*.5f)/(w*.74f),u=ca-sa*spread,v=sa+ca*spread;
      float d=.02f;
      while(d<16 && !blocked(locX+u*d,locY+v*d))d+=.035f;
      depth[j/2]=d;
      int height=limit(int(w*.68f/d),2,h*3);
      float a=locX+u*d,b=locY+v*d;
      bool side=fabsf(a-roundf(a))<.055f;
      int stone=int((side?b:a)*5)%5;
      const uint16_t walls[]={0xa47d,0xfa4b,0x2f3b};
      uint16_t col=tint(walls[roundN],limit(int(104-d*12)-(side?18:0)-(stone==0?18:0),16,99));
      ui.fillRect(j,cy-height/2,2,height,col);
      if(height>14)ui.drawFastHLine(j,cy,2,0x294a);
    }
    // Sort billboards from back to front and clip each stripe at the wall.
    int order[11];float z[11],lat[11];
    for(int i=0;i<=10;i++){
      float dx=(i==10?9.5f:objects[i].x)-locX,dy=(i==10?9.5f:objects[i].y)-locY;
      z[i]=dx*ca+dy*sa;lat[i]=dy*ca-dx*sa;
      int j=i;while(j && z[order[j-1]]<z[i]){order[j]=order[j-1];j--;}order[j]=i;
    }
    static const uint8_t art[6][8]={{},{66,126,255,165,255,60,102,195},{0,60,126,90,90,126,60,0},
       {0,24,24,126,126,24,24,0},{24,60,126,255,126,60,24,0},{255,129,129,129,141,129,129,255}};
    const uint16_t colors[]={0,0xf962,0xff60,0x67ec,0xff34,0x3fff};
    for(int p=0;p<11;p++){
      int i=order[p],kind=i==10?5:objects[i].type;
      if(!kind || z[i]<.08f)continue;
      int sc=limit(int(w*.052f/z[i]),1,12);
      int a=w/2+int(lat[i]*w*.74f/z[i])-4*sc;
      for(int xx=limit(a,0,w);xx<a+8*sc && xx<w;xx++)if(depth[xx/2]+.05f>z[i])
        for(int yy=0;yy<8;yy++)if(art[kind][yy]&(128>>((xx-a)/sc)))
          ui.drawFastVLine(xx,cy+(yy-4)*sc,sc,kind==5 && leftVault()?0x8410:colors[kind]);
    }
    if(!plusId){
      ui.drawFastHLine(w/2-3,cy,7,0xffff);ui.drawFastVLine(w/2,cy-3,7,0xffff);
      ui.fillRoundRect(w/2-6,h-34,13,24,3,0x528b);ui.fillRect(w/2-3,h-33,6,21,0x94b2);
      if(millis()-shotN<130)ui.fillCircle(w/2,h-36,6,0xff47);
      if(millis()-hitN<240)ui.drawRect(0,0,w,h,0xf800);
    }
    if(plusId==4 || held){
      for(int j=0;j<11;j++)for(int i=0;i<11;i++)
        ui.fillRect(3+i*3,17+j*3,3,3,mazes[roundN][j][i]=='#'?0x39cc:0x1082);
      for(auto &o:objects)if(o.type==1 || o.type==4)ui.fillRect(3+int(o.x)*3,17+int(o.y)*3,3,3,0xff23);
      ui.fillRect(30,44,3,3,0x07ff);ui.fillRect(3+int(locX)*3,17+int(locY)*3,3,3,0xffff);
      ui.drawPixel(3+int(locX*3+ca*3),17+int(locY*3+sa*3),0xf81f);
    }
    ui.fillRect(0,0,w,13,0x1083);ui.fillRect(0,h-13,w,13,0x1083);
    text(3,3,String("L")+(roundN+1)+"  "+plusScore,fg);
    text(w-58,3,String("Left ")+leftVault(),accent);
    center(h-10,!leftVault()?String("Exit: bottom right"):plusId?String("Collect lanterns"):String("HP ")+lifeN+"  Ammo "+ammoN,fg);
  }
  uint8_t gems[12][7]={};int gemX=3,gemY=0,gemColor=1,nextGem=2;
  int laneN=1,foeLane=0,foeY=0,fuelN=0,carX=0,laserY=0,laserX=0;
  void settleGem(){
    gems[gemY][gemX]=gemColor;
    int combo=0;
    for(;;){
      bool removeG[12][7]={};int n=0;
      for(int j=0;j<12;j++)for(int i=0;i<7;i++)if(gems[j][i]){
        for(int dirX:{0,1}){
          int dirY=1-dirX;
          if(i+2*dirX>=7 || j+2*dirY>=12)continue;
          if(gems[j][i]==gems[j+dirY][i+dirX] && gems[j][i]==gems[j+2*dirY][i+2*dirX])
            for(int a=0;a<3;a++)removeG[j+dirY*a][i+dirX*a]=true;
        }
      }
      for(int i=0;i<7;i++){
        int put=11;for(int j=11;j>=0;j--)if(removeG[j][i])n++;else if(gems[j][i])gems[put--][i]=gems[j][i];
        while(put>=0)gems[put--][i]=0;
      }
      if(!n)break;
      plusScore+=n*10*(++combo);
    }
    gemX=3;gemY=0;gemColor=nextGem;nextGem=1+random(4);
    if(gems[0][3])finishPlus();
  }
  void plusClick(){
    if(stageN!=1){
      stageN=1;lifeN=3;stepsN=plusScore=roundN=0;frameN=millis();
      hitN=shotN=frameN-2000;laneN=1;foeLane=random(3);foeY=0;fuelN=3;
      carX=ui.width()/2;laserY=0;
      if(plusId==0 || plusId==4)loadVault();
      if(plusId==2){memset(gems,0,sizeof(gems));gemX=3;gemY=0;gemColor=1+random(4);nextGem=1+random(4);}
      if(plusId==3)for(int i=0;i<6;i++)objects[i]={float(random(10,ui.width()-10)),float(-20*i),1};
      return;
    }
    if(!plusId)vaultShot();
    if(plusId==1 && fuelN){fuelN--;shotN=millis();}
    if(plusId==2){while(gemY<11 && !gems[gemY+1][gemX])gemY++;settleGem();}
    if(plusId==3 && !laserY){laserY=ui.height()-20;laserX=carX;}
  }
  void plusMove(int d){
    if(stageN!=1 || abs(d)!=1)return;
    if(plusId==1)laneN=limit(laneN+d,0,2);
    if(plusId==2 && gemX+d>=0 && gemX+d<7 && !gems[gemY][gemX+d])gemX+=d;
  }
  void plusTick(uint32_t now){
    if(waitRelease || stageN!=1 || now-frameN<42)return;
    frameN=now;dirty=true;stepsN++;
    int w=ui.width(),h=ui.height();
    if(!plusId || plusId==4){walkVault(now);return;}
    if(plusId==1){
      foeY+=3+limit(plusScore/10,0,5);
      if(foeY>h-33 && foeY<h-5 && foeLane==laneN && now-shotN>=850){
        foeY=0;foeLane=random(3);hitN=now;if(--lifeN==0)finishPlus();
      }else if(foeY>=h){foeY=0;foeLane=random(3);plusScore++;if(plusScore%5==0)fuelN=limit(fuelN+1,0,3);}
    }
    if(plusId==2 && stepsN%limit(12-plusScore/180,3,12)==0){
      if(gemY==11 || gems[gemY+1][gemX])settleGem();else gemY++;
    }
    if(plusId==3){
      if(abs(dir)==1)carX=limit(carX+dir*4,8,w-9);
      if(laserY)laserY=limit(laserY-7,0,h);
      for(int i=0;i<6;i++){
        auto &o=objects[i];o.y+=.9f+limit(plusScore/100,0,4)*.32f;
        if(laserY && fabsf(o.x-laserX)<8 && fabsf(o.y-laserY)<8){plusScore+=10;laserY=0;}
        else if(o.y>=h-12){hitN=now;if(--lifeN<=0){finishPlus();break;}}
        else continue;
        o.x=random(10,w-10);o.y=-random(10,80);
      }
    }
  }
  void plusDraw(){
    int w=ui.width(),h=ui.height();
    if(stageN!=1){
      const char *a[]={"Turn L/R  Walk U/D","L/R switch lanes","Match 3 in a line","L/R steer  Tap fire","Turn L/R  Walk U/D"};
      const char *b[]={"Tap fire / melee","Tap for shield","L/R move  Tap drop","Stop falling drones","Find five lights"};
      center(10,plusNames[plusId],accent);center(32,stageN==3?String("Vault cleared!"):stageN==2?String("Score ")+plusScore:String(a[plusId]),fg);
      center(48,b[plusId],fg);center(68,String("Best ")+plusBest[plusId],soft);
      box(12,h-41,w-24,22,"Click to start",true);center(h-11,toast.length()?toast:String("Hold to leave"),soft);return;
    }
    if(!plusId || plusId==4){vaultDraw();return;}
    ui.fillScreen(0x1085);
    if(plusId==2){
      const uint16_t gemsInk[]={0x20e8,0x07ff,0xfacb,0xffa5,0x87ee};
      int s=(h-16)/12;
      for(int j=0;j<12;j++)for(int i=0;i<7;i++)ui.fillRoundRect(4+i*s,14+j*s,s-1,s-1,2,gemsInk[gems[j][i]]);
      ui.fillRect(4+gemX*s,14+gemY*s,s-1,s-1,gemsInk[gemColor]);
      text(w-32,24,"Next",soft);ui.fillRect(w-26,40,10,10,gemsInk[nextGem]);
    }else if(plusId==1){
      ui.fillCircle(w/2,27,17,0xfc74);ui.fillRect(0,35,w,h-35,0x3190);
      for(int j=0;j<3;j++)for(int i=0;i<6;i++)ui.fillRect(w/2-45+j*30,35+(stepsN*4+i*23)%(h-35),2,9,fg);
      for(int i=0;i<2;i++){
        int a=w/2+((i?laneN:foeLane)-1)*30,b=i?h-20:foeY;
        ui.fillRoundRect(a-8,b,16,17,3,i?0x4efd:0xfa49);ui.fillRect(a-6,b+4,12,6,0x1807);
        ui.fillRect(a-6,b+14,4,2,0xff30);ui.fillRect(a+2,b+14,4,2,0xff30);
        if(i && millis()-shotN<850)ui.drawCircle(a,b+8,14,0x07ff);
      }
      text(4,17,String("Shield ")+fuelN,fg);
    }else{
      for(int i=0;i<31;i++)ui.drawPixel(i*37%w,(i*47+stepsN)%h,soft);
      for(int i=0;i<6;i++){
        auto &o=objects[i];ui.fillCircle(o.x,o.y,5,0xb2fb);ui.fillRect(o.x-7,o.y,15,3,0xfb28);ui.fillRect(o.x-1,o.y,3,2,fg);
      }
      if(laserY)ui.fillRect(laserX-1,laserY,3,8,0xff30);
      ui.fillTriangle(carX,h-21,carX-8,h-4,carX+8,h-4,0x67ff);
    }
    ui.fillRect(0,0,w,12,0x1085);text(4,2,String("Score ")+plusScore,fg);
    if(plusId!=2)text(w-41,2,String("HP ")+lifeN,accent);
    if(millis()-hitN<200)ui.drawRect(0,0,w,h,0xf800);
  }

  // Bonus arcade. 0 ready, 1 playing, 2 reaction cue, 3 finished.
  int records[3]={},modeB=0,bonus=0,points=0,gate=0,flightGap=0,cursorB=4,lights=0;
  float altitude=0,velocityB=0;
  uint32_t lastB=0,waitB=0;
  int crossMask(int i){
    int m=1<<i;
    if(i%3)m|=1<<(i-1);
    if(i%3<2)m|=1<<(i+1);
    if(i>=3)m|=1<<(i-3);
    if(i<6)m|=1<<(i+3);
    return m;
  }
  void finishB(bool won){
    modeB=3;
    if(won && (!records[bonus] || (bonus==0?points>records[bonus]:points<records[bonus]))){
      records[bonus]=points;
      if(!commitBlock("arcade2",records))hint("Best in RAM only");
    }
  }
  void tapB(){
    uint32_t now=millis();
    if(!modeB || modeB==3){
      points=0;modeB=1;lastB=now;
      if(!bonus){altitude=ui.height()/2;velocityB=-2;gate=ui.width();flightGap=ui.height()/2;}
      if(bonus==1)waitB=1200+random(3000);
      if(bonus==2){
        lights=0;cursorB=4;
        for(int i=0;i<5;i++)lights^=crossMask(random(9));
        if(!lights)lights=crossMask(4);
      }
    }else if(!bonus)velocityB=-3.3f;
    else if(bonus==1){
      points=modeB==2?limit(int(now-lastB),1,99999):0;finishB(points>0);
    }else{
      lights^=crossMask(cursorB);points++;if(!lights)finishB(true);
    }
  }
  void tickB(uint32_t now){
    if(modeB!=1)return;
    if(bonus==1 && now-lastB>=waitB){modeB=2;lastB=now;dirty=true;}
    if(bonus || now-lastB<40)return;
    lastB=now;dirty=true;velocityB+=0.32f;altitude+=velocityB;gate-=2;
    if(gate< -11){gate=ui.width();flightGap=random(43,ui.height()-36);}
    if(gate==12)points++;
    if(altitude<19 || altitude>ui.height()-7 || (gate<=32 && gate>=14 && fabs(altitude-flightGap)>16))finishB(points>0);
  }
  void drawB(){
    int w=ui.width(),h=ui.height();
    text(3,4,labelArcade(bonus),accent);text(w-55,4,String("Best ")+records[bonus],fg);
    if(!modeB || modeB==3){
      const char *tips[]={"Tap to fly","Tap when GO appears","Turn off all lights"};
      String result=bonus==1?(points?String(points)+" ms":String("Too soon!")):String(points)+(bonus?" moves":" gates");
      center(40,modeB?result:String(tips[bonus]),fg);
      if(!modeB && bonus==2)center(56,"Tap flips a cross",soft);
      center(78,"Click to start",accent);center(h-14,toast.length()?toast:String("Hold to exit"),soft);
    }else if(!bonus){
      ui.fillRect(gate,15,10,flightGap-15-21,accent);ui.fillRect(gate,flightGap+21,10,h-flightGap-21,accent);
      ui.fillCircle(27,int(altitude),5,0xff30);ui.fillCircle(29,int(altitude)-1,1,0);
      ui.fillRect(20,int(altitude),6,3,fg);center(17,String(points),fg);
    }else if(bonus==1){
      center(h/2-8,modeB==2?"GO!":"Wait",modeB==2?0x7fe0:0xf986,2);
    }else{
      for(int i=0;i<9;i++){
        int a=w/2-42+i%3*28,b=20+i/3*28;
        ui.fillRoundRect(a+2,b+2,23,23,4,lights&(1<<i)?0xff30:panel);
        if(i==cursorB)ui.drawRect(a,b,27,27,fg);
      }
      center(h-15,String("Moves ")+points,soft);
    }
  }
  String labelArcade(int i){
    const char *titles[]={"Petal Flight","Quick Bud","Lights Out"};return titles[i];
  }

  void savePet(){
    if(!petChanged)return;
    friends.stats[friends.chosen]=pet;
    if(commitBlock("pets1",friends))petChanged=false;

  }
  void tickPet(uint32_t now){
    if(now-petAt>=60000){
      petAt=now;pet.minutes++;petChanged=true;
      if(pet.minutes%3==0 && pet.food)pet.food--;
      if(pet.minutes%4==0 && pet.joy)pet.joy--;
      if(pet.minutes%5==0 && pet.energy)pet.energy--;
      if(pet.minutes%15==0)savePet();
    }
    if(page==PET && now-petFrame>=180){petFrame=now;dirty=true;}
  }
  void care(){
    if(petChoice==0)pet.food=limit(pet.food+20,0,100);
    if(petChoice==1){
      if(pet.energy<8 || pet.food<5){hint("Feed or nap first");return;}
      pet.joy=limit(pet.joy+20,0,100);pet.energy-=8;pet.food-=5;
    }
    if(petChoice==2)pet.energy=limit(pet.energy+25,0,100);
    petAction=millis();petChanged=true;
  }
  void drawPet(){
    int w=ui.width(),h=ui.height(),cx=w/2,t=millis()/180;
    bool busy=petAction && millis()-petAction<1700;
    bool nap=busy && petChoice==2;
    int y=34+(nap?3:busy && petChoice==1?-(t%4)*3:(t%6<3?2:0));
    text(3,3,nick[friends.names[friends.chosen]],accent);text(w-62,3,String(pet.minutes)+" min",soft);
    int bars[]={pet.food,pet.joy,pet.energy};
    const char *labels[]={"Food","Joy","Rest"};
    for(int i=0;i<3;i++){
      int x=i*w/3+3;
      text(x,14,labels[i],fg);ui.fillRect(x,23,w/3-6,3,panel);
      ui.fillRect(x,23,bars[i]*(w/3-6)/100,3,bars[i]<20?0xfaa5:accent);
    }
    ui.fillRoundRect(cx-23,70,46,5,2,panel);
    buddy(cx,y,3,t,nap);
    if(nap)text(cx+23,y+5,"Zz",accent);
    if(busy && !petChoice){ui.fillCircle(cx-30,y+18,5,0xfb28);ui.drawFastVLine(cx-30,y+10,4,0x87e0);}
    center(79,busy?(nap?"Zzz":petChoice?"Whee!":"Yum!"):pet.food<20?"Hungry":pet.energy<20?"Sleepy":pet.joy<20?"Play with me":String(species[friends.chosen])+" / "+mood[friends.chosen],fg);
    const char *actions[]={"Feed","Play","Nap","Name"};
    for(int i=0;i<4;i++)box(2+i*w/4,h-36,w/4-4,18,actions[i],i==petChoice);
    center(h-11,toast.length()?toast:String("U/D pet  L/R action"),soft);
    show();
  }

  // Health readings are from this station's own connection.
  void clearStats(){
    worst=best=samples=sum=head=drops=0; weak=false;lossCount=burst=reason=0;
    memset(history,0,sizeof(history)); memset(roomValue,0,sizeof(roomValue));
  }
  void remember(){
    int at=0;
    while(at<recentCount && strcmp(ssid,recent[at])) at++;
    if(at==recentCount && recentCount<4) recentCount++;
    for(int i=limit(at,0,3);i>0;i--) strcpy(recent[i],recent[i-1]);
    strcpy(recent[0],ssid);
  }
  void disconnectLink(){
    checkpoint();if(route){stopRouter();}
    stopSpeed();nextRetry=0; WiFi.disconnect(false,false); phase=0; status="Offline"; note("Disconnected");
  }
  void wifiTick(uint32_t now){
    burst=0; for(int i=0;i<lossCount;i++)if(now-lossTimes[i]<60000)burst++;
    if(!phase && nextRetry && (int32_t)(now-nextRetry)>=0){
      nextRetry=0;
      if(opt.retry && !finding && !strcmp(saved.name,ssid) && saved.name[0]){
        phase=1;started=now;status="Retrying...";
      }
    }
    if(!phase) return;
    if(phase==1){
      if(now-started<400) return;
      WiFi.begin(ssid,pass[0]?pass:nullptr); phase=2; started=now; return;
    }
    if(now-netAt<1000) return;
    netAt=now;
    if(WiFi.status()==WL_CONNECTED && WiFi.SSID()==ssid){
      if(phase!=3){ configTime(0,0,"time.cloudflare.com","pool.ntp.org");rtt=jitterMs=-1;gatewayResult="Ping router";connectedAt=now; remember();recall(); note("Online"); }
      phase=3; nextRetry=0; signalDb=WiFi.RSSI();audit();
      status=quality(signalDb);
      if(signalDb<worst) worst=signalDb;
      if(!best || signalDb>best) best=signalDb;
      history[head]=signalDb; head=(head+1)%72;
      sum+=signalDb; samples++;
      threshold=-85+5*opt.warn;
      bool low=opt.warn && signalDb<threshold;
      if(low && !weak){ note("Weak signal"); if(page<=HEALTH) hint("Weak signal"); }
      if(!low && weak) note("Signal OK");
      weak=low;
      if(now==connectedAt || now-lastWrite>=600000)checkpoint();
    }else if(phase==3){
      if(route)stopRouter();
      stopSpeed();reason=lostCode;
      lossTimes[2]=lossTimes[1];lossTimes[1]=lossTimes[0];lossTimes[0]=now;
      if(lossCount<3)lossCount++;
      if(burst<3 && ++burst==3){note("Loss burst");hint("3 losses in 60s");}
      drops++;checkpoint(true); note(String("Drop code ")+reason); weak=false;
      status="Link lost"; phase=0;
      if(opt.retry){ phase=4; started=now; WiFi.reconnect(); status="Retrying..."; }
      else WiFi.disconnect(false,false);
    }else if(now-started>20000){
      WiFi.disconnect(false,false); phase=0;if(opt.retry && saved.name[0] && !strcmp(saved.name,ssid) && !strcmp(saved.pw,pass))nextRetry=now+30000;status="Failed - check details"; note("Join failed");
    }
    if(page!=PLAY && page!=PLUSGAME && page!=BONUS && page!=LIGHT && !keyboard() && page!=LOCKED) dirty=true;
  }
  // Configurable NEC controls and Bloom peer notifications.
  String remoteLabel(int k){
    if(family==0){
      if(!k) return "Power";
      const char *up[]={"Volume +","Temp +","Speed +","Source +","Volume +","Brighter","Next"};
      const char *dn[]={"Volume -","Temp -","Speed -","Source -","Volume -","Dimmer","Previous"};
      return k==1?up[device]:dn[device];
    }
    if(family==1 && device<2) return k==0?"Open":k==1?"Stop":"Close";
    if(family==1 && device==5) return k==0?"Warmer":k==1?"Cooler":"Reset";
    return k==0?"Trigger":k==1?"Clear":"Reset count";
  }
  void remoteClick(int k){
    if(family){
      if(family==1 && device<2){hint("Needs paired opener");return;}
      if(family==1 && device==5){
        weatherLimit=k==2?30:limit(weatherLimit+(k==0?1:-1),-40,80);
        hint(String("Alert >= ")+weatherLimit+" C");return;
      }
      if(k==2){packets[family-1]=0;lastEvent[family-1]="";hint("Local count reset");return;}
      sendFrame('E',title()+" "+remoteLabel(k));return;
    }
    if(k>=3 || !(nec.valid[device]&(1<<k))){editIR(k%3);return;}
    IrSender.sendNEC(nec.addr[device][k],nec.cmd[device][k],0);
    logIR(String(irNames[device])+" NEC "+remoteLabel(k));
  }

  // Arcade
  void fruit(){
    int k=random(320);
    for(int i=0;i<320;i++){
      int p=(k+i)%320; bool freeCell=true;
      for(int j=0;j<len;j++) if(sx[j]+20*sy[j]==p) freeCell=false;
      if(freeCell){ foodX=p%20; foodY=p/20; return; }
    }
  }
  void newGame(){
    score=0; over=false; autoFire=false; ship=80; shield=0; gameAt=millis();
    for(int i=0;i<4;i++){ rockX[i]=random(7,153); rockY[i]=15-i*32; }
    len=4; heading=nextHeading=1;
    for(int i=0;i<len;i++){ sx[i]=9-i; sy[i]=8; }
    fruit(); ballX=80; ballY=40; vx=2; vy=2; bat=80;
    initExtra(); life=3; flash=0; px=py=ey=2.5f; ex=6.5f; angle=0; shotAt=0;
    waitRelease=true;
  }
  void endGame(){
    over=true;
    if(score>high[game]){
      high[game]=score;
      if(storageOK) store.putBytes("scores",high,sizeof(high));
    }
  }
  bool wall(float a,float b){
    return a<1 || b<1 || a>=9 || b>=9 ||
      (a>4 && a<6 && b>4 && b<6);
  }
  void arena(){
    float ca=cosf(angle),sa=sinf(angle);
    float dx=ex-px,dy=ey-py,z=dx*ca+dy*sa,side=dy*ca-dx*sa;
    int centerX=z>0.1f?80+(int)(100*side/z):-1000;
    int half=z>0.1f?limit((int)(30/z),1,58):0;
    ui.fillRect(0,20,160,46,panel);
    ui.fillRect(0,66,160,46,tint(0x632D,70));
    for(int i=0;i<160;i+=2){
      float t=(i-80)/100.0f,d=0.04f;
      while(d<13 && !wall(px+d*(ca-t*sa),py+d*(sa+t*ca))) d+=0.045f;
      int h=limit((int)(51/d),2,46);
      ui.fillRect(i,66-h,2,2*h,tint(0x8CFF,limit(102-int(9*d),22,100)));
      if(z>0.1f && z<d && abs(i-centerX)<half){
        ui.fillRect(i,66-half,2,2*half,tint(0xFA46,100));
        if(abs(i-centerX)<half*2/3) ui.fillRect(i,66-half/2,2,half/3+1,fg);
      }
    }
    ui.drawFastHLine(75,66,11,fg); ui.drawFastVLine(80,61,11,fg);
    ui.fillRect(70,91,20,22,panel); ui.fillRect(76,84,8,22,accent);
    if(flash>0) ui.fillCircle(80,82,7,fg);
  }
  void playTick(uint32_t now){
    if(over || waitRelease || game==5) return;
    int period=game==1?limit(190-score*5,70,190):game==3?45:34;
    if(now-gameAt<(uint32_t)period) return;
    gameAt=now; dirty=true;
    int step=abs(x)>650?(x>0?4:-4):0;
    if(game==4){breakTick(step);return;}
    if(game==0){
      ship=limit(ship+step,9,150);
      if(shield) shield--;
      for(int i=0;i<4;i++){
        rockY[i]+=limit(2+score/14,2,6);
        if(rockY[i]>117){ rockY[i]=-10; rockX[i]=random(7,153); score++; }
        if(shield<=85 && abs(ship-rockX[i])<9 && abs(99-rockY[i])<9){ endGame(); return; }
      }
    }else if(game==1){
      heading=nextHeading;
      int nx=(sx[0]+(heading==1)-(heading==-1)+20)%20;
      int ny=(sy[0]+(heading==2)-(heading==-2)+16)%16;
      bool eat=nx==foodX && ny==foodY;
      for(int i=0;i<len-!eat;i++) if(nx==sx[i] && ny==sy[i]){ endGame(); return; }
      if(eat){ score++; len++; }
      for(int i=len-1;i>0;i--){ sx[i]=sx[i-1]; sy[i]=sy[i-1]; }
      sx[0]=nx; sy[0]=ny;
      if(len==320) endGame(); else if(eat) fruit();
    }else if(game==2){
      bat=limit(bat+step,16,143); ballX+=vx; ballY+=vy;
      if(ballX<=3 || ballX>=156){ vx=-vx; ballX=limit(ballX,3,156); }
      if(ballY<=24) vy=abs(vy);
      if(ballY>=100 && vy>0 && abs(ballX-bat)<18 && ballY<=104){
        vy=-limit(2+score/5,2,5); ballY=99; score++;
        vx=ballX<bat?-3:3;
      }
      if(ballY>111) endGame();
    }else{
      if(step) angle+=step*0.026f;
      float ca=cosf(angle),sa=sinf(angle);
      float v=abs(y)>650?(y>0?-0.14f:0.14f):0;
      if(!wall(px+ca*v,py)) px+=ca*v;
      if(!wall(px,py+sa*v)) py+=sa*v;
      float dx=ex-px,dy=ey-py,d=sqrtf(dx*dx+dy*dy);
      if(flash) flash--;
      bool shot=false;
      if(autoFire && now-shotAt>=190){
        shotAt=now; flash=2;
        shot=dx*ca+dy*sa>0 && fabsf(dy*ca-dx*sa)<0.32f;
        for(float f=0.03f;shot && f<d;f+=0.04f) if(wall(px+dx*f/d,py+dy*f/d)) shot=false;
      }
      if(shot || d<0.5f){
        if(shot) score++; else if(--life<=0){ endGame(); return; }
        ex=px<5?8.3f:1.7f; ey=random(2)?1.6f:8.4f;
      }else{
        float speed=limit(4+score,4,13)*0.01f;
        float tx=px,ty=py;
        if(wall(ex-dx*speed/d,ey-dy*speed/d)){
          if(fabsf(dx)>fabsf(dy)) ty=py<5?3:7;
          else tx=px<5?3:7;
        }
        float ax=ex+limit(int((tx-ex)*25),-1,1)*speed;
        float ay=ey+limit(int((ty-ey)*25),-1,1)*speed;
        if(!wall(ax,ey)) ex=ax;
        if(!wall(ex,ay)) ey=ay;
      }
    }
  }
  void drawGame(){
    if(game>=4)extraDraw();
    else if(game==0){
      for(int i=0;i<26;i++) ui.drawPixel(i*37%160,21+i*31%90,soft);
      for(int i=0;i<4;i++) if(rockY[i]>=17) ui.fillCircle(rockX[i],rockY[i],5,tint(0xFD26,100));
      ui.fillTriangle(ship,91,ship-7,106,ship+7,106,accent);
      if(shield>85) ui.drawCircle(ship,99,11,fg);
    }else if(game==1){
      ui.fillRect(0,18,160,96,panel);
      for(int i=0;i<len;i++) ui.fillRect(8*sx[i],18+6*sy[i],7,5,i?accent:fg);
      ui.fillCircle(foodX*8+3,21+foodY*6,3,tint(0xFBC2,100));
    }else if(game==2){
      ui.fillRoundRect(bat-16,104,32,6,2,accent); ui.fillCircle(ballX,ballY,3,fg);
    }else arena();
    ui.fillRect(0,0,160,17,panel); ui.fillRect(0,114,160,14,panel);
    text(5,5,String("Score ")+score,fg); text(91,5,String("Best ")+high[game],soft);
    if(over){
      box(9,39,142,28,game==5 || (game==4 && score==36)?"CLEARED":"ROUND OVER",true,2); box(9,71,142,20,"Click to restart",false);
    }
    if(game>=4){text(4,117,game==4?"Left/right paddle":"Slide gap / order 1-8",fg);return;}
    text(4,117,game==0?(shield?"Recharging":"Click shield"):game==1?"Wrap edges":game==2?"L/R paddle":String(autoFire?"Firing  HP ":"Click fire  HP ")+life,fg);
  }

  int count(){
    switch(page){
      case LAYOUT:return 3;case CLOCKAPP:return 7;case GUARD:return 8;case OPENASK:return 2;
      case TVLIST:return tvCount;case ACLIST:return acCount;case TVAPP:return 10;case ACAPP:return 12;case IRLOG:return 6;
      case ROOT:return 16; case LINK:return 13;case ARCHIVE:return recentCount;case RECORD:return 26; case HEALTH:return 9;
      case PICK:return found+1; case AUDIT:return 8; case SHARE:return 4;case SPEED:return 12;
      case SAVEASK:case FORGET:return 2;
      case LIVE:return liveMode==0?5:liveMode==1?10:liveMode==2?4:liveMode==3?5:7;
      case IRMENU:return 10; case SUBMENU:return 12; case NRFMENU:return 11;
      case REMOTE:return family?3:6; case ARCADE:return 14; case TOOLS:return 9;
      case INFO:return 9; case STYLE:return 7; case SETTINGS:return 12;
      case RGBEDIT:return 3; case RECENT:return recentCount; case ROOMS:return 12;
      case LOGS:return logs; case DETAIL:return 8; case RESETASK:return 2;
      default:return 0;
    }
  }
  String title(){
    if(page>=LAYOUT){
      const char *extraTitles[]={"Home","Clock","Guardian","Devices","TV presets","AC presets","IR history","Arcade","Open Wi-Fi","TV brand","AC family"};
      return extraTitles[page-LAYOUT];
    }
    if(page==STUDIO)return "Studio";
    if(page==NECEDIT)return "NEC";
    if(page==BONUS)return labelArcade(bonus);
    if(page==ROOT) return "BLOOM";
    if(page==LIVE){const char *titles[]={"Text","Range map","Environment","Tuning","Telemetry"};return titles[liveMode];}
    if(page<=SETTINGS) return root[page-1];
    if(page==REMOTE) return family==0?irNames[device]:family==1?subNames[device]:nrfNames[device];
    const char *names[]={"Recent","Room log","Events","Link details","Signal","Network","Password","Custom RGB","Stick test","Stopwatch","Timer","Light","Calculator","Reset?","Arcade","Locked","Join Wi-Fi","AP check","Hotspot","Speed test","Save?","Forget?","Peer link","Draft","Spectrum","Module wiring","Pip","Saved Wi-Fi","Snapshot","Spikes","Perimeter"};
    return names[page-RECENT];
  }
  String label(int k){
    if(page==LAYOUT)return layouts[k];
    if(page==OPENASK)return k?"Join open Wi-Fi":"Cancel";
    if(page==CLOCKAPP){
      if(!k)return nova.twelve?"12 hour":"24 hour";
      if(k==1)return nova.alarm?"Alarm on":"Alarm off";
      if(k<4)return String(k==2?"Hour ":"Min ")+hm(nova.hour,nova.minute);
      return k==4?"Stopwatch":k==5?"Timer":"Sync via Wi-Fi";
    }
    if(page==GUARD){
      if(!k)return nova.wifi?"Wi-Fi on":"Wi-Fi off";
      if(k==1)return nova.autoJoin?"Boot join on":"Boot join off";
      if(k==4)return String("Seen devices ")+seen;
      return k==2?"Check my AP":k==3?"Live signal":k==5?"Events":k==6?"Clear seen list":"Forget Wi-Fi";
    }
    if(page==TVLIST)return tvSet[k].name;
    if(page==ACLIST)return acSet[k];
    if(page==TVAPP){
      if(!k)return tvSet[nova.tv].name;
      if(k==9)return "My TV keys";
      if(tvSet[nova.tv].cmd[k-1]==255)return String(tvKey[k-1])+" --";
      return tvKey[k-1];
    }
    if(page==ACAPP){
      if(!k)return acSet[nova.ac];
      if(k>=9)return String("Save to slot ")+(k-8);
      if(k>=6){
        auto &slot=myCool[k-6];
        return String(k-5)+(slot.temp?String("  ")+int(slot.temp)+"C "+fanName[slot.fan]:String("  Empty"));
      }
      if(k==1)return String("Cool ")+int(nova.temp)+" C";
      if(k==2)return String("Fan ")+fanName[nova.fan];
      return k==3?"Send cool / on":k==4?"Send off":"My AC keys";
    }
    if(page==IRLOG)return irLog[k].length()?irLog[k]:String("--");
    if(page>=PICK) return extraLabel(k);
    if(page==ROOT) return k==15 && homeMode()==2?"Home layout":root[k];
    if(page==LINK){
      if(k==12)return "Guardian / Wi-Fi";
      const char *labels[]={"Available networks","Network name","Password","Connect","Link details","Save auto-join","Speed test","Phone hotspot","Recent names","Forget Wi-Fi","Link health","Saved Wi-Fi info"};
      if(k==1 && ssid[0]) return String(ssid);
      if(k==2 && pass[0]) return "Password  ********";
      if(k==3) return phase==3?"Disconnect":phase?"Cancel":(pass[0]||requiresKey)?"Connect":"Join open network";
      return labels[k];
    }
    if(page==HEALTH){
      const char *a[]={"Signal graph","Link details","Room readings","Event log","DNS test","Weak alert","Clear readings","AP check","USB CSV"};
      if(k==8)return csv?"USB CSV on":"USB CSV off";
      if(k==5) return opt.warn?String("Warn below ")+(-85+opt.warn*5):String("Warning off");
      return a[k];
    }
    if(page==IRMENU) return k==0?"TV presets":k==1?"AC presets":k==2?"Test history":irNames[k-3];
    if(page==SUBMENU){const char *more[]={"Spectrum","Select band","Environment","Pocket pager","Telemetry","Perimeter check"};return k<6?subNames[k]:more[k-6];}
    if(page==NRFMENU){const char *more[]={"Spectrum","Range map","Radio text","Telemetry","Select channel","2.4 GHz spikes"};return k<5?nrfNames[k]:more[k-5];}
    if(page==REMOTE){
      if(family)return remoteLabel(k);
      if(k<3)return remoteLabel(k)+((nec.valid[device]&(1<<k))?" *":"");
      return String("Edit ")+remoteLabel(k-3);
    }
    if(page==ARCADE){
      if(k>=9)return plusNames[k-9];
      if(k>=6)return labelArcade(k-6);
      const char *a[]={"Star Dash","Snake","Solo Pong","Mini Blaster","Brick Burst","Tile Shift"}; return a[k];
    }
    if(page==TOOLS){
      const char *a[]={"Stopwatch","Timer","Calculator","Screen light","Stick test","Lock controls","Blank screen","Module wiring","Pets / Pip"}; return a[k];
    }
    if(page==INFO){
      switch(k){
        case 0:return String("Chip ")+ESP.getChipModel();
        case 1:return String("CPU ")+ESP.getCpuFreqMHz()+" MHz";
        case 2:return String("Free RAM ")+ESP.getFreeHeap()/1024+" KB";
        case 3:return String("PSRAM ")+ESP.getPsramSize()/1048576+" MB";
        case 4:return String("Free PS ")+ESP.getFreePsram()/1024+" KB";
        case 5:return String("Flash ")+ESP.getFlashChipSize()/1048576+" MB";
        case 6:return String("Sketch ")+ESP.getSketchSize()/1024+" KB";
        case 7:return String("Chip temp ")+String(temperatureRead(),1)+" C";
        default:return String("Up ")+timeText(millis());
      }
    }
    if(page==STYLE){
      const char *speeds[]={"Off","Fast","Normal","Slow"};
      switch(k){
        case 0:return themes[opt.theme];
        case 1:return "Custom RGB";
        case 2:return String("Brightness ")+opt.dim*10+"%";
        case 3:return opt.big?"Text large":"Text small";
        case 4:return String("Slide ")+speeds[opt.anim];
        case 5:return String("Rotation ")+opt.flip*90+" deg";
        default:return opt.boot?"Splash on":"Splash off";
      }
    }
    if(page==SETTINGS){
      const char *timeouts[]={"Never","15s","30s","60s","5min"};
      const char *rates[]={"Slow","Normal","Fast"};
      switch(k){
        case 0:return String("Idle ")+timeouts[opt.idle];
        case 1:return String("Sensitivity ")+(opt.sensitivity+1);
        case 2:return String("Repeat ")+rates[opt.repeat];
        case 3:return opt.invX?"X reversed":"X normal";
        case 4:return opt.invY?"Y reversed":"Y normal";
        case 5:return "Recalibrate";
        case 6:return opt.retry?"Retry on":"Retry off";
        case 7:return "Save settings";
        case 8:return "Reset Bloom";
        case 10:return "Theme Studio";
        case 11:return "Home layout";
        default:return "Stick test";
      }
    }
    if(page==RGBEDIT){
      if(!k) return String("Red   ")+opt.r+"/31";
      if(k==1) return String("Green ")+opt.g+"/63";
      return String("Blue  ")+opt.b+"/31";
    }
    if(page==DETAIL){
      switch(k){
        case 0:return status;
        case 1:return phase==3?WiFi.localIP().toString():String("IP unavailable");
        case 2:return phase==3?String("GW ")+WiFi.gatewayIP().toString():String("Gateway --");
        case 3:return String("Drops ")+drops;
        case 4:return String("Worst ")+worst+" dBm";
        case 5:return String("Best ")+best+" dBm";
        case 6:return samples?String("Mean ")+sum/samples+" dBm":String("Mean --");
        default:return phase==3?String("Up ")+timeText(millis()-connectedAt):String("Offline");
      }
    }
    if(page==ROOMS) return String("Room ")+(k+1)+(roomValue[k]?String("   ")+roomValue[k]+" dBm":String("   --"));
    if(page==RECENT) return recent[k];
    if(page==LOGS) return events[k];
    if(page==RESETASK) return k?"Erase Bloom data":"Cancel";
    return "";
  }
  void drawList(){
    int n=count(),pick=sel[page],lines=(ui.height()-46)/(opt.big?26:20);
    int start=limit(pick-1,0,n>lines?n-lines:0);
    String sub=status;
    if(page==ROOT) sub=phase || status!="Offline"?status:String("Pocket console  /  2.0");
    if(page==IRMENU)sub=pick<2?"Pick a profile":pick==2?"Last six sends":"My NEC keys";
    if(page==LAYOUT)sub="Click to apply";
    if(page==CLOCKAPP)sub=clockText()+" "+today();
    if(page==GUARD)sub=phase==3?authText+" / "+watch:String("Hotspot + USB list");
    if(page==OPENASK)sub="No Wi-Fi encryption";
    if(page==TVAPP)sub=pick?String(tvSet[nova.tv].name)+" / "+tvProto[tvSet[nova.tv].fmt]:String("Click brand list");
    if(page==TVLIST)sub=String(pick+1)+"/"+tvCount+" "+tvProto[tvSet[pick].fmt];
    if(page==ACLIST)sub=String(pick+1)+"/"+acCount+"  Check model";
    if(page==ACAPP && pick>=6 && pick<9)sub=myCool[pick-6].temp?String(acSet[myCool[pick-6].protocol]):String("Save a slot below");
    else if(page==ACAPP)sub=pick?String(acSet[nova.ac]):String("Click profile list");
    if(page==IRLOG)sub=irLog[pick];
    if(page==SUBMENU || page==NRFMENU)sub=family==page-IRMENU?tuning():String("Bloom peer link");
    if(page==REMOTE)sub=!family?String("* saved / tap to send"):family==1 && device<2?String("Paired opener needed"):family==1 && device==5?readingLabel(0,0)+" / alert "+weatherLimit:String("Peer event / ")+radioState;

    if(page==STYLE || page==SETTINGS || page==RGBEDIT) sub="Left / right to adjust";
    if(page==STYLE && pick==5)sub="Also turns joystick";
    if(page==STYLE && pick==2) sub="Color only / BL fixed";
    if(page==TOOLS) sub=pick==2?"Integer math / no decimals":"Local utilities";
    if(page==ARCADE) sub=pick>=9?String("Best ")+plusBest[pick-9]:pick>=6?String("Best ")+records[pick-6]+(pick==7?" ms":pick==8?" moves":" gates"):pick==3?"Click toggles fire":String("Personal best  ")+high[pick];
    if(page==INFO) sub="Device diagnostics";
    if(page==ROOMS) sub="Click to record RSSI";
    if(page==LOGS) sub="Uptime / Last 12 events";
    if(page==RESETASK) sub="Preferences + scores";

    if(page==RECENT) sub=String(recent[pick]).substring(0,24);
    if(page==LINK && pick==1 && ssid[0]) sub=ssid;
    if(page==LINK && pick==5) sub="Local flash / opt in";
    if(page==PICK) sub=finding?"Please wait":"+ needs password";
    if(page==PICK && pick<found)sub=authName(choiceAuth[pick])+" "+quality(choiceDb[pick]);
    if(page==SAVEASK)sub="Unencrypted flash!";
    if(page==FORGET)sub="Key, AP and history";
    if(page==SHARE)sub=route?"Private AP active":"Requires NAPT";
    if(page==AUDIT)sub="Current AP only";
    if(page==SPEED)sub=testing?"Phone: IP:8080":pick<2 && speedText=="Select test"?"Cloudflare / HTTPS":speedText;
    if(page==ARCHIVE)sub=diskOK?"Local flash":"RAM only";
    if(page==RECORD)sub=recordLabel(pick);
    if(page==REMOTE && family && pick==2 && !(family==1 && (device<2 || device==5)))sub=String("Local RX count ")+packets[family-1];
    if(page==LIVE){
      sub=liveMode==3?String("L/R on freq  Apply"):liveMode==2?(active<0?radioState:String("Peer data / 120s")):radioState;
      if(liveMode==0 && pick==4)sub=String("Received: ")+inbox[family-1];
      if(liveMode==0 && pick==1)sub=String("Draft: ")+radioText[family-1];
      if(liveMode==4 && pick==2)sub=String("Peer: ")+peerData[family-1];
    }
    if(page==HEALTH && pick==8)sub="Serial 115200";
    if(page==LINK && pick==0 && phase==0 && status=="Offline")sub="2.4 GHz / select SSID";
    if(page==HEALTH && pick==4) sub="Resolves example.com";
    int capacity=(ui.width()-10)/6;
    if((int)sub.length()>capacity){
      int pos=(millis()/360)%((int)sub.length()-capacity+5);
      int offset=limit(pos-2,0,(int)sub.length()-capacity);
      sub=sub.substring(offset,offset+capacity);
    }
    text(5,21,sub,(page==HEALTH || page==LINK) && phase==3 && sub==status?dbColor(signalDb):soft);
    int h=opt.big?26:20;
    for(int j=0;j<lines && start+j<n;j++){
      int i=start+j, yy=34+j*h;
      box(5,yy,ui.width()-15,h-2,label(i),i==pick,opt.big?2:1);
    }
    if(n>lines){
      ui.fillRect(ui.width()-6,35,2,lines*h-4,panel);
      ui.fillRect(ui.width()-6,35+((lines*h-16)*pick)/(n-1),2,12,accent);
    }
  }
  void rotateUI(){
    lcd.setRotation(opt.flip>=2?3:1);
    ui.setRotation(opt.flip&1);
  }
  void draw(){
    palette();
    for(int j=0;j<ui.height();j++)ui.drawFastHLine(0,j,ui.width(),tint(bg,100-j*65/ui.height()));
    if(page==STUDIO){desktop(true);show();return;}
    if(page==ROOT && homeMode()!=1){launcher();show();return;}
    if(page==DEVICES){deviceList();show();return;}
    if(page==PLUSGAME){plusDraw();show();return;}
    if(page==PLOT){signalChart();show();return;}
    if(page==NECEDIT){drawIR();show();return;}
    if(page==BONUS){drawB();show();return;}
    String foot="Click select   Hold back";
    if(page==PLAY){
      ui.setRotation(0);ui.fillScreen(panel);drawGame();
      if((opt.flip&1) && gameCopy){
        memcpy(gameCopy,ui.getBuffer(),40960);
        ui.setRotation(1);ui.fillScreen(panel);
        for(int j=0;j<102;j++)for(int i=0;i<128;i++)ui.drawPixel(i,29+j,gameCopy[(j*128/102)*160+i*160/128]);
        center(8,"BLOOM ARCADE",fg);center(141,"Hold to exit",soft);
      }
      show();return;
    }
    if(page==SPIKES || page==PERIM){fieldDraw();return;}
    if(page==WIRING){drawWiring();return;}
    if(page==PET){drawPet();return;}
    if(page==LIGHT){ ui.fillScreen(0xffff); show(); return; }
    if(page==LOCKED){ center(40,"LOCKED",fg,2); center(77,"Hold 2s to unlock",soft); show(); return; }
    if(keyboard()){
      keyScreen(); foot="Click type   Hold cancel";
    }else{
      statusBar();
      if(count()) drawList();
      if(page==GRAPH){liveGraph();foot="L/R tune  Click view";}
      if(page==ROOT) foot="Hold for layouts";
      if(page==RECENT) foot="Click to use   Hold back";
      if(page==JOYTEST){
        text(5,25,String("X ")+x+"   Y "+y,fg);
        ui.drawCircle(ui.width()/2,75,32,soft); ui.fillCircle(ui.width()/2+limit(x/72,-30,30),75+limit(y/72,-30,30),5,held?fg:accent);
      }
      if(page==COUNTDOWN || page==STOPWATCH){
        bool watch=page==STOPWATCH;
        uint32_t t=watch?elapsed+(running?millis()-clockStart:0):remaining;
        center(40,timeText(t),fg,2);
        center(74,watch?String("Lap ")+timeText(lap):counting?String("Running"):String("L/R change minutes"),soft);
        foot=watch?"Click run  L reset R lap":"Click run    Hold back";
      }
      if(page==CALC){
        text(6,21,String(rhs),fg);
        for(int i=0;i<16;i++) box(4+(i%4)*((ui.width()-8)/4),34+(i/4)*20,(ui.width()-8)/4-2,18,String("789/456*123-C0=+"[i]),calcIndex==i);
      }
    }
    if(toast.length()) foot=toast;
    if(!toast.length() && ui.width()==128 && page!=GRAPH)foot=keyboard()?"Click / hold cancel":"Click / hold back";
    text(4,ui.height()-11,foot,fg); show();
  }

  void change(int d){
    int k=sel[page];
    if(page==STYLE){
      switch(k){
        case 0:opt.theme=(opt.theme+9+d)%9;break;
        case 1:opt.theme=8;go(RGBEDIT);break;
        case 2:opt.dim=2+(opt.dim-2+9+d)%9;break;
        case 3:opt.big^=1;break;
        case 4:opt.anim=(opt.anim+4+d)%4;break;
        case 5:opt.flip=(opt.flip+d+4)%4;rotateUI();waitRelease=true;break;
        case 6:opt.boot^=1;break;
      }
    }else if(page==RGBEDIT){
      if(!k) opt.r=(opt.r+32+d)%32;
      if(k==1) opt.g=(opt.g+64+d)%64;
      if(k==2) opt.b=(opt.b+32+d)%32;
    }else if(page==SETTINGS){
      switch(k){
        case 0:opt.idle=(opt.idle+5+d)%5;break;
        case 1:opt.sensitivity=(opt.sensitivity+5+d)%5;break;
        case 2:opt.repeat=(opt.repeat+3+d)%3;break;
        case 3:opt.invX^=1;break;
        case 4:opt.invY^=1;break;
        case 6:opt.retry^=1;break;
        default:return;
      }
    }else if(page==HEALTH && k==5) opt.warn=(opt.warn+4+d)%4;
    else return;
    saveSoon();
  }
  void calcPress(){
    char c="789/456*123-C0=+"[calcIndex];
    if(c=='C'){ lhs=rhs=0; op=-1; newNum=false; return; }
    if(c>='0' && c<='9'){
      if(newNum){ rhs=0; newNum=false; }
      if(rhs>=0 && rhs<10000000) rhs=rhs*10+c-'0';
      return;
    }
    if(op!=-1 && !newNum){
      if(op=='/' && rhs==0){ hint("Cannot divide by zero"); newNum=true; return; }
      int64_t v=lhs;
      if(op=='+') v+=rhs;
      if(op=='-') v-=rhs;
      if(op=='*') v*=rhs;
      if(op=='/') v/=rhs;
      if(v>99999999 || v< -99999999){ hint("Out of range"); v=0; }
      rhs=v;
    }
    lhs=rhs; op=c=='='?-1:c; newNum=true;
  }
  void click(){
    dirty=true;
    if(ringing){ringing=false;return;}
    int k=sel[page]; uint32_t now=millis();
    switch(page){
      case LAYOUT:applyHome(k);break;
      case OPENASK:back();if(k)startJoin(true);break;
      case GUARD:guardClick(k);break;
      case DEVICES:trustDevice();break;
      case CLOCKAPP:clockClick(k);break;
      case TVLIST:nova.tv=k;back();sel[TVAPP]=1;saveNova();break;
      case ACLIST:nova.ac=k;back();sel[ACAPP]=1;saveNova();break;
      case TVAPP:
        if(!k){go(TVLIST);sel[TVLIST]=nova.tv;}
        else if(k==9){family=0;device=0;go(REMOTE);}
        else sendTV(k-1);break;
      case ACAPP:
        if(!k){go(ACLIST);sel[ACLIST]=nova.ac;}
        else if(k<3)presetStep(k,1);
        else if(k>=9){
          myCool[k-9]={nova.ac,nova.temp,nova.fan};
          hint(commitBlock("cool3",myCool)?"AC preset saved":"RAM only");
        }else if(k>=6){
          auto &slot=myCool[k-6];
          if(!slot.temp){hint("Empty slot");break;}
          nova.ac=slot.protocol;nova.temp=slot.temp;nova.fan=slot.fan;sel[page]=3;
          if(saveNova())hint("Ready - click to send");
        }else if(k==5){family=0;device=1;go(REMOTE);}
        else sendClimate(k==3);break;
      case IRLOG:back();break;
      case PLUSGAME:plusClick();break;
      case STUDIO:studioClick();break;
      case NECEDIT:confirmIR();break;
      case BONUS:tapB();break;
      case ROOT:
        if(k==12){go(CLOCKAPP);break;}
        if(k==13){go(GUARD);break;}
        if(k==14){plusId=0;stageN=0;go(PLUSGAME);break;}
        if(k==15){if(homeMode()==2){if(tempGrid){tempGrid=false;sel[ROOT]=0;}else pickerHome();}
          else{tempGrid=true;sel[ROOT]=0;}break;}
        if(k==10){go(PET);break;}if(k==11){openStudio();break;}
        if(k>=2 && k<=4)family=k-2;go(k+1);break;
      case LINK:netClick(k);break;
      case RECENT:
        requiresKey=false; nextRetry=0; strcpy(ssid,recent[k]); memset(pass,0,sizeof(pass)); sel[LINK]=2; back();break;
      case NAMEKEY:case PASSKEY:case MESSAGE:keyClick();break;
      case AUDIT:case PICK:case SAVEASK:case FORGET:case SPEED:case SHARE:case LIVE:extraClick(k);break;
      case GRAPH:if(active<0)startRadio();else compareView=!compareView;break;
      case PET:if(petChoice==3){
        auto &n=friends.names[friends.chosen];n=(n+1)%12;petChanged=true;
      }else care();break;
      case WIRING:checkModule();break;
      case ARCHIVE:showing=k;go(RECORD);break;
      case RECORD:back();break;
      case SPIKES:stopRadio();windows=hits=edges=0;highNow=false;startedCheck=checkAt=millis();startRadio();break;
      case PERIM:
        if(active<0){startRadio();break;}
        beacon=!beacon;beats=gaps=0;missing=false;lastBeat=millis()-10000UL;
        radioState=beacon?"Starting":"Listening";break;
      case HEALTH:
        if(k==0) go(PLOT);
        if(k==1) go(DETAIL);
        if(k==2) go(ROOMS);
        if(k==3) go(LOGS);
        if(k==4){
          if(phase!=3){ hint("Connect first");break; }
          IPAddress ip; bool ok=WiFi.hostByName("example.com",ip)==1;
          hint(ok?"DNS resolved":"DNS failed"); note(ok?"DNS OK":"DNS failed");
        }
        if(k==7)go(AUDIT);
        if(k==8){
          csv=!csv;if(csv)Serial.println("uptime_ms,online,rssi_dbm,drops,last_reason,ap_changed,loss_burst");
          hint(csv?"CSV 115200 on":"CSV off");
        }
        if(k==5) change(1);
        if(k==6){ clearStats();checkpoint();hint("Readings cleared"); }
        break;
      case ROOMS:
        if(phase==3){ roomValue[k]=WiFi.RSSI();checkpoint();if(diskOK)hint("Room reading saved"); }
        else hint("Connect first");
        break;
      case IRMENU:case SUBMENU:case NRFMENU:{
        if(page==IRMENU){if(k<3){go(k==0?TVAPP:k==1?ACAPP:IRLOG);break;}k-=3;}
        family=page-IRMENU;device=k;
        int offset=family==1?6:5;
        if(family==1 && k==11){openCheck(PERIM);break;}
        if(family==2 && k==10){openCheck(SPIKES);break;}
        if(!family || k<offset){go(REMOTE);if(family==2 || (family==1 && k>=2 && k<=5))startRadio();}
        else if(k==offset){beforeGraphKHz=khz;beforeGraphChannel=channel;stopRadio();chartN=filled=0;compareView=false;go(GRAPH);startRadio();}
        else if(family==2 && k==9){liveMode=3;go(LIVE);}

        else{
          const int subModes[]={3,2,0,4},nrfModes[]={1,0,4};
          liveMode=family==1?subModes[k-7]:nrfModes[k-6];go(LIVE);
          if(liveMode!=3)startRadio();
        }
        break;
      }
      case REMOTE:remoteClick(k);break;
      case ARCADE:if(k>=9){plusId=k-9;stageN=0;go(PLUSGAME);break;}if(k>=6){bonus=k-6;modeB=0;go(BONUS);break;}if((opt.flip&1)&&!gameCopy){hint("Use landscape");break;}game=k;newGame();go(PLAY);break;
      case PLAY:
        if(over) newGame();
        else if(game==0 && !shield) shield=115;
        else if(game==3) autoFire=!autoFire;
        break;
      case TOOLS:
        if(k<6){ const int tools[]={STOPWATCH,COUNTDOWN,CALC,LIGHT,JOYTEST,LOCKED};go(tools[k]); }
        else if(k==7){checkResult="";go(WIRING);}
        else if(k==8)go(PET);
        else{ asleep=true; lcd.fillScreen(0);waitRelease=true; }
        break;
      case SETTINGS:
        if(k==5) calibrate();
        else if(k==7){ hint("Settings saved");save(); }
        else if(k==8) go(RESETASK);
        else if(k==9) go(JOYTEST);
        else if(k==10){openStudio();}
        else if(k==11)pickerHome();
        else change(1);
        break;
      case STYLE:case RGBEDIT:change(1);break;
      case RESETASK:
        if(!k) back();
        else if(storageOK && store.clear()){ pending=false; ESP.restart(); }
        else hint("Reset unavailable");
        break;
      case CALC:calcPress();break;
      case STOPWATCH:
        if(running) elapsed+=now-clockStart; else clockStart=now;
        running=!running;break;
      case COUNTDOWN:
        if(!remaining) remaining=60000;
        counting=!counting; timerStart=now;break;
      case LIGHT:case PLOT:case DETAIL:case INFO:case LOGS:back();break;
    }
  }
  void moveStick(int d){
    dirty=true; int step=d>0?1:-1;
    if(page==GRAPH && abs(d)==1){tuneBy(step,false);chartN=0;startRadio();return;}
    if(page==PERIM && !beacon && abs(d)==1){linkID=1+(linkID-1+step+99)%99;beats=gaps=0;missing=false;return;}
    if(page==PET){if(abs(d)==2)cyclePet(step);else petChoice=(petChoice+step+4)%4;petAction=0;return;}
    if(page==WIRING){sel[WIRING]=(sel[WIRING]+step+3)%3;checkResult="";return;}
    if(abs(d)==1 && page==LIVE && liveMode==3 && !sel[page]){tuneBy(step,false);return;}
    if(page==NECEDIT){
      if(abs(d)==2)sel[page]=(sel[page]+3+step)%3;
      else if(sel[page]<2)draftIR[sel[page]]+=step;
      return;
    }
    if(page==STUDIO){
      if(abs(d)==2)sel[page]=(sel[page]+13+step)%13;
      else studioChange(step);
      return;
    }
    if(page==ROOT && homeMode()!=1){
      if(!homeMode() && abs(d)==2){tempGrid=true;return;}
      sel[page]=(sel[page]+16+step*(abs(d)==1?1:4))%16;
      if(!homeMode() && garden.motion){dockShift=step*9;sceneryAt=millis();}
      return;
    }
    if(page==DEVICES){if(seen)visitor=(visitor+step+seen)%seen;return;}
    if(page==PLUSGAME){plusMove(d);return;}
    if(abs(d)==1 && page==CLOCKAPP){clockChange(sel[page],step);return;}
    if(abs(d)==1 && (page==TVAPP || page==ACAPP)){presetStep(sel[page],step);return;}
    if(page==BONUS){
      if(bonus==2 && modeB==1)cursorB=(cursorB+9+step*(abs(d)==1?1:3))%9;
      return;
    }
    if(keyboard()){
      if(abs(d)==1){ int n=row==4?5:10; col=(col+step+n)%n; }
      else{ if(row==4) col*=2; row=(row+step+5)%5; if(row==4) col/=2; }
    }else if(page==PLAY){
      if(game==5)tileMove(d);
      if(game==1 && d!=-heading) nextHeading=d;
    }else if(page==CALC){
      calcIndex=(calcIndex+16+step*(abs(d)==1?1:4))%16;
    }else if(page==STOPWATCH && abs(d)==1){
      if(step<0){ running=false; elapsed=lap=0; }
      else lap=elapsed+(running?millis()-clockStart:0);
    }else if(page==COUNTDOWN && !counting && abs(d)==1){
      remaining=limit(int(remaining/60000)+step,1,99)*60000UL;
    }else if(count()){
      if(abs(d)==1){
        if(page==STYLE || page==SETTINGS || page==RGBEDIT || (page==HEALTH && sel[page]==5)) change(step);
        else if(step<0) back();
        else if(page==ROOT) click();
      }else sel[page]=(sel[page]+step+count())%count();
    }
  }
  void background(uint32_t now){
    clockTick(now);observe(now);pingPoll();
    if(novaDirty && now-novaAt>950){novaDirty=false;saveNova();}
    if(((page==ROOT && !homeMode() && garden.motion) || (page==STUDIO && preview.motion)) &&
        now-sceneryAt>=(dockShift?32:100)){sceneryAt=now;dirty=true;}
    pollPicker();wifiTick(now);serialStats(now);
    if(testing){
      if(now-testAt>90000 || phase!=3) stopSpeed();
      else http.handleClient();
    }
    if(pending && now-saveAt>1100) save();
    if(toast.length() && now-toastAt>1900){ toast=""; dirty=true; }
    pollRadio(now);fieldTick(now);tickPet(now);

    if(counting){
      if(now-timerStart>=remaining){ remaining=0;counting=false;hint("Timer finished");note("Timer done"); }
      else remaining-=now-timerStart;
      timerStart=now;
    }
    if(now-redrawAt>200){
      redrawAt=now;
      if(page==PERIM || page==RECORD || page==GRAPH || page==REMOTE || page==LIVE || page==PICK || page==SHARE || page==INFO || page==JOYTEST || page==STOPWATCH || page==COUNTDOWN) dirty=true;
    }
  }
public:
  void begin(){
    pinMode(4,INPUT_PULLUP); analogReadResolution(12);
    setupModules();IrSender.begin(irPin);
    SPI.begin(12,misoPin,11,8); lcd.initR(INITR_BLACKTAB); lcd.setSPISpeed(20000000);
    Serial.begin(115200);load(); rotateUI();
    gameCopy=(uint16_t*)malloc(40960);
    if(!ui.getBuffer() || !old.getBuffer()){
      lcd.fillScreen(0);lcd.setCursor(10,55);lcd.print("Buffer error");while(true)delay(1000);
    }
    randomSeed(esp_random()); ui.setTextWrap(false); palette();
    bloomBoot();readHardwarePrefs();
    if(storageOK && store.getBytesLength("sprout")==sizeof(pet))store.getBytes("sprout",&pet,sizeof(pet));
    loadGarden();loadNova();
    if(!restoreBlock("cool3",myCool))memset(myCool,0,sizeof(myCool));
    for(auto &slot:myCool)if(slot.protocol>=acCount || slot.temp<18 || slot.temp>30 || slot.fan>3)slot={};
    if(!restoreBlock("known1",known) || known.used>16)known=Known();
    restoreBlock("plus1",plusBest);
    WiFi.persistent(false); WiFi.mode(nova.wifi?WIFI_STA:WIFI_OFF); WiFi.setAutoReconnect(false);
    esp_event_handler_register(WIFI_EVENT,WIFI_EVENT_STA_DISCONNECTED,onLoss,this);
    setupSpeed();loadHistory();readProfile();note("Boot"); if(!storageOK) note("No storage");
    idleAt=millis();draw();
  }
  void loopOnce(){
    uint32_t now=millis();
    background(now);now=millis();
    x=(cx-analogRead(6))*(opt.invX?-1:1);
    y=(cy-analogRead(7))*(opt.invY?-1:1);
    for(int i=0;i<opt.flip;i++){int tmp=x;x=y;y=-tmp;}
    int dz=1100-150*opt.sensitivity;
    dir=0;
    if(abs(x)>dz || abs(y)>dz) dir=abs(x)>abs(y)?(x>0?1:-1):(y>0?2:-2);
    bool down=digitalRead(4)==LOW;
    if(dir || down) idleAt=now;
    const uint32_t timeouts[]={0,15000,30000,60000,300000};
    if(!asleep && opt.idle && page!=PLAY && page!=PLUSGAME && page!=BONUS && page!=LIGHT && page!=JOYTEST && page!=PERIM && page!=SPIKES &&
       now-idleAt>timeouts[opt.idle]){
      asleep=true; lcd.fillScreen(0);
    }
    if(asleep){
      if(down || dir){ asleep=false;waitRelease=true;dirty=true; }
      else{ delay(30);return; }
    }
    if(waitRelease){
      if(!down && !dir){ waitRelease=false;held=false;lastDir=0; }
    }else{
      if(down && !held){ heldAt=now;longPress=false; }
      uint32_t duration=page==LOCKED?2000:700;
      if(down && !longPress && now-heldAt>=duration){ longPress=true;back(); }
      if(!down && held && !longPress && page!=LOCKED) click();
      if(!down && !held && dir && (dir!=lastDir || (int32_t)(now-repeatAt)>=0)){
        moveStick(dir);repeatAt=now+(dir==lastDir?220-65*opt.repeat:420);
      }
      lastDir=dir;held=down;
    }
    if(page==PLAY) playTick(now);
    if(page==BONUS)tickB(now);
    if(page==PLUSGAME)plusTick(now);
    if(dirty && !asleep) draw();
    delay(page==PLAY || page==PLUSGAME || page==BONUS?3:17);
  }
};

BloomApp bloom;
void setup(){ bloom.begin(); }
void loop(){ bloom.loopOnce(); }
