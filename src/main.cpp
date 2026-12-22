// Native QNX program (NOT module/guest: Diag init fails there, SDK api.md).
// Read-only: only Diag::read (UDS 22). No clear/codes/control/routine/write.
// Health check (NBT_LAUNCH=check) exits 0 before any window/GL. Mock/sim
// data exists only in the separate desktop build (-DMDECK_SIM, src/sim.cpp).
// v0.2.4: bridge 1.20 unified, touch optional (controller fallback),
// status + live-settings declared (release/package.args), Beat heartbeat
// around post-ready GL setup. Version is passed to package.py at signing
// (coordinator, seq 12007); this constant only stamps the log.
#include "app_render.hpp"
#include "nbt/app/car_data.hpp"
#include "nbt/app/clock.hpp"
#include "nbt/app/diag.hpp"
#include "nbt/app/lifecycle.hpp"
#include "nbt/app/log.hpp"
#include "nbt/app/video.hpp"
#include "nbt/frontend/save_file.hpp"
#include "nbt/controller/input.hpp"
#include "nbt/touch/input.hpp"
#include <GLES2/gl2.h>
#include <pthread.h>
#include <string.h>
#include <unistd.h>
using namespace mdeck;
static State g_state; static pthread_mutex_t g_mu=PTHREAD_MUTEX_INITIALIZER;
static volatile bool g_run=true;
static nbt::app::Lifecycle* g_lc=NULL;
// Editable settings (Options menu): persisted to the app-private folder
// (NBT_DATA_DIR/settings.txt). No data dir -> defaults, nothing written
// anywhere else. Main thread only (input callbacks + render loop).
static UiState g_ui; static char g_settings_path[512]="";
#ifndef TG_VERSION
#define TG_VERSION "development"
#endif
static const char* kVersion=TG_VERSION;
static bool g_options_saved=false;  // settings.txt existed at load
// DME mode mirrored for the poll thread (g_ui is main-thread only).
static volatile int g_dme_mode=kDmeAuto;
static volatile int g_mode_poll=kPageFull;  // page mirror for poll thread
static volatile bool g_menu_open_poll=false;
static void sync_dme_mode(){ g_dme_mode=g_ui.set.dme_mode; }
// Persist off the main thread (SDK frontend::SaveWriter: synced
// .next + rename on its own thread; the head-unit disk can take
// seconds and syncing here would stall render/heartbeat).
// Toast/log fire on the main loop when the writer goes idle, so
// SAVED is never claimed before the write lands. Same-path submits
// coalesce in the writer, so wheel/tilt edit bursts write once.
static nbt::frontend::SaveWriter g_writer;
static bool g_save_pending=false;
static bool g_save_toast=false;
static char g_save_note[128]="";
static bool save_settings(bool toast=true){
  sync_dme_mode();
  if(!g_settings_path[0]){
    nbt::app::log_info("settings: no data dir, not saved");
    if(toast) ui_show_toast(g_ui,kToastNotSaved,nbt::app::monotonic_ms());
    return false; }
  char buf[256]; serialize_settings(g_ui.set,buf,sizeof buf);
  if(!g_writer.submit(g_settings_path,buf,strlen(buf))){
    nbt::app::log_info("settings: writer refused submit, not saved");
    if(toast) ui_show_toast(g_ui,kToastNotSaved,nbt::app::monotonic_ms());
    return false; }
  g_save_pending=true; g_save_toast=g_save_toast||toast;
  snprintf(g_save_note,sizeof g_save_note,
    "settings saved units=%s shift_rpm=%d mode=%s",
    units_name(g_ui.set.units),g_ui.set.shift_rpm,mode_name(g_ui.set.mode));
  return true; }
static void save_poll(){
  if(!g_save_pending||g_writer.busy()) return;
  bool ok=g_writer.finish(NULL,NULL); g_save_pending=false;
  nbt::app::log_info("%s",ok?g_save_note:"settings: SAVE FAILED");
  if(g_save_toast) ui_show_toast(g_ui,ok?kToastSaved:kToastNotSaved,
                nbt::app::monotonic_ms());
  g_save_toast=false; }
// Menu just closed (Done / outside tap / OPTION toggle): persist and
// toast, even if the last change already saved, so closing always
// confirms. Callers that already saved on close return before this.
static void toast_if_menu_closed(bool was_open){
  if(was_open&&!g_ui.menu_open) save_settings(); }
static void load_settings(const char*data_dir){
  if(!data_dir||!data_dir[0]){
    nbt::app::log_info("settings: no data dir, defaults"); return; }
  snprintf(g_settings_path,sizeof g_settings_path,"%s/settings.txt",data_dir);
  FILE*f=fopen(g_settings_path,"r");
  if(!f){ nbt::app::log_info("settings: none at %s, defaults",g_settings_path);
    return; }
  g_options_saved=true;
  char buf[512]; size_t n=fread(buf,1,sizeof buf-1,f); fclose(f); buf[n]=0;
  g_ui.set=parse_settings(buf); sync_dme_mode();
  nbt::app::log_info("settings loaded units=%s shift_rpm=%d mode=%s",
    units_name(g_ui.set.units),g_ui.set.shift_rpm,mode_name(g_ui.set.mode)); }
// Live-settings (Manager/phone mirror of OPTIONS; see settings.hpp for
// the precedence rule). Marker file records the last live values seen,
// so a phone edit made while the app was closed applies at startup
// while saved on-car OPTIONS are never clobbered by declared defaults.
// No data dir: no marker/OPTIONS persistence, live values apply as-is.
static char g_live_path[512]="";
static void apply_live_settings(nbt::app::Lifecycle&lc,bool startup){
  static const char*kKeys[5]={"units","shift_rpm","mode","warm_target",
                              "dme_mode"};
  // Marker: previous live snapshot, same key=value shape as settings.txt
  // (shift_rpm as a number, units kmh/mph, mode full/gear/rpm).
  char marker[5][16]={"","","","",""}; bool have_marker=false;
  if(g_live_path[0]){ FILE*f=fopen(g_live_path,"r");
    if(f){ have_marker=true; char buf[256];
      size_t n=fread(buf,1,sizeof buf-1,f); fclose(f); buf[n]=0;
      Settings m=parse_settings(buf);
      snprintf(marker[0],sizeof marker[0],"%s",m.units==kMph?"mph":"kmh");
      snprintf(marker[1],sizeof marker[1],"%d",m.shift_rpm);
      snprintf(marker[2],sizeof marker[2],"%s",mode_key(m.mode));
      snprintf(marker[3],sizeof marker[3],"%d",m.warm_target);
      snprintf(marker[4],sizeof marker[4],"%s",
               dme_mode_key(m.dme_mode)); } }
  bool changed=false, seen=false;
  char cur[5][16]={"","","","",""};
  for(int i=0;i<5;i++){
    const char*v=lc.settings().get(kKeys[i]);
    if(!v) continue; seen=true;
    snprintf(cur[i],sizeof cur[i],"%s",v);
    bool eq=have_marker&&!strcmp(marker[i],v);
    if(live_should_apply(startup,have_marker,eq,g_options_saved)){
      if(apply_live_setting(g_ui.set,kKeys[i],v)) changed=true;
      nbt::app::log_info("live-settings %s=%s applied",kKeys[i],v);
    } else if(startup)
      nbt::app::log_info("live-settings %s=%s kept OPTIONS value",kKeys[i],v);
  }
  const char*dbg=lc.settings().get("debug_log");
  if(dbg){ seen=true; nbt::app::log_set_debug(!strcmp(dbg,"on")); }
  if(changed) save_settings();
  // Record the live snapshot just seen (merge: keep marker values for
  // keys the manager did not supply this time).
  if(seen&&g_live_path[0]){
    char buf[224];
    const char*u=cur[0][0]?cur[0]:(have_marker?marker[0]:"kmh");
    const char*r=cur[1][0]?cur[1]:(have_marker?marker[1]:"6800");
    const char*md=cur[2][0]?cur[2]:(have_marker?marker[2]:"full");
    const char*wt=cur[3][0]?cur[3]:(have_marker?marker[3]:"90");
    const char*dm=cur[4][0]?cur[4]:(have_marker?marker[4]:"auto");
    snprintf(buf,sizeof buf,"units=%s\nshift_rpm=%s\nmode=%s\n"
             "warm_target=%s\ndme_mode=%s\n",u,r,md,wt,dm);
    if(g_writer.submit(g_live_path,buf,strlen(buf)))
      g_save_pending=true; }
}
// Controller: OPTION opens/closes Options, wheel scrolls (menu) / cycles
// page (main) / changes value (editing), push selects, tilts adjust,
// Back closes menu then exits app, Menu exits app from anywhere.
static void on_controller(void*,const nbt_controller_wire_state&st,const nbt::controller::Event&ev){
  bool was_open=g_ui.menu_open;
  if(ev.pressed||ev.rotation) nbt::app::log_info("controller pressed=0x%x keys=0x%x rot=%d menu=%d sel=%d edit=%d",
    ev.pressed,st.keys,ev.rotation,g_ui.menu_open?1:0,g_ui.sel,g_ui.editing?1:0);
  if(ev.pressed&NBT_CONTROLLER_MENU){ nbt::app::log_info("exit: Menu"); if(g_lc) g_lc->request_stop(); return; }
  if(ev.pressed&NBT_CONTROLLER_BACK){
    UiAction ba=ui_back(g_ui);
    if(ba==kUiExitApp){ nbt::app::log_info("exit: Back"); if(g_lc) g_lc->request_stop(); }
    else if(ba==kUiCloseMenu||ba==kUiChanged){
      nbt::app::log_info("options: Back closed menu/edit"); save_settings(); }
    else nbt::app::log_info("focus: Back returned to page");
    return; }
  if(ev.pressed&NBT_CONTROLLER_OPTION){ ui_option_key(g_ui);
    nbt::app::log_info("options: %s",g_ui.menu_open?"open":"closed"); }
  if(ev.pressed&NBT_CONTROLLER_PUSH){
    UiAction a=ui_push(g_ui);
    if(a==kUiLaunchToggle)
      nbt::app::log_info("launch: push phase=%d speed=%.0f",
        g_ui.launch.phase,g_ui.launch.last_kmh);
    nbt::app::log_info("options: push menu=%d sel=%d edit=%d",
      g_ui.menu_open?1:0,g_ui.sel,g_ui.editing?1:0);
    if(a==kUiChanged) save_settings(); }  // Done close: toast below
  if(ev.pressed&NBT_CONTROLLER_TILT_LEFT){ if(ui_tilt(g_ui,-1)) save_settings(); }
  if(ev.pressed&NBT_CONTROLLER_TILT_RIGHT){ if(ui_tilt(g_ui,1)) save_settings(); }
  if(ev.pressed&NBT_CONTROLLER_TILT_UP){
    if(g_ui.menu_open){ if(ui_wheel(g_ui,-1)) save_settings(); }
    else if(!g_ui.top_focus){ ui_top_open(g_ui);
      nbt::app::log_info("focus: top menu sel=%d",g_ui.top_sel); } }
  if(ev.pressed&NBT_CONTROLLER_TILT_DOWN){
    if(g_ui.menu_open){ if(ui_wheel(g_ui,1)) save_settings(); }
    else if(g_ui.top_focus){ g_ui.top_focus=false;
      nbt::app::log_info("focus: tilt down returned to page"); }
    else if(ui_wheel(g_ui,1)) save_settings(); }
  if(ev.rotation){ bool ch=ui_wheel(g_ui,(int)ev.rotation);
    nbt::app::log_info("wheel rot=%d menu=%d sel=%d mode=%s",
      ev.rotation,g_ui.menu_open?1:0,g_ui.sel,mode_name(g_ui.set.mode));
    if(ch) save_settings(); }
  toast_if_menu_closed(was_open); }  // OPTION toggle / Done close
static TouchTracker g_touch;
static void on_touch(void*,const nbt::touch::Event&ev){
  // Tap commits on release, swipe scrolls (pages on main, selection/
  // value in Options), Cancel discards -- see settings.hpp. A tap on
  // the visible EXIT button (kExitHit) exits from anywhere, menu
  // included; a swipe starting there does not.
  Gesture g=g_touch.feed((int)ev.phase,ev.x,ev.y);
  if(ev.phase==nbt::touch::Down||ev.phase==nbt::touch::Move){
    g_ui.press_x=ev.x; g_ui.press_y=ev.y; }
  else { g_ui.press_x=-1; g_ui.press_y=-1; }
  if(g.kind==kGestureNone){
    if(ev.phase==nbt::touch::Down)
      nbt::app::log_info("touch down x=%d y=%d menu=%d",
        ev.x,ev.y,g_ui.menu_open?1:0);
    return; }
  nbt::app::log_info("touch %s x=%d y=%d dx=%d dy=%d menu=%d",
    g.kind==kGestureTap?"tap":"swipe",g.x,g.y,g.dx,g.dy,
    g_ui.menu_open?1:0);
  if(g.kind==kGestureTap&&rect_hit(kExitHit,g.x,g.y)){
    nbt::app::log_info("exit: EXIT button");
    if(g_lc) g_lc->request_stop(); return; }
  bool was_open=g_ui.menu_open, changed;
  if(g.kind==kGestureTap)
    changed=g_ui.menu_open?ui_touch_menu(g_ui,g.x,g.y)
                          :ui_touch_main(g_ui,g.x,g.y);
  else
    changed=g_ui.menu_open?ui_swipe_menu(g_ui,g.x,g.y,g.dx,g.dy)
                          :ui_swipe_main(g_ui,g.dx,g.dy);
  if(changed) save_settings();  // change toast
  toast_if_menu_closed(was_open); }  // Done / outside-tap close toast
static void put(int bank,int ci,Reading r){ pthread_mutex_lock(&g_mu);
  if(ci<0) g_state.bank[bank].rpm=r; else if(ci==99) g_state.trans=r;
  else g_state.bank[bank].ch[ci]=r; pthread_mutex_unlock(&g_mu); }
// Timed DID read via request(): Diag::read() has NO timeout argument
// (SDK default 2000 ms), so one silent ECU could stall RPM for
// seconds. RPM path 300 ms, temps 500 ms; a miss keeps the last good
// value (freshness grays it after 3 s).
static nbt::app::Diag::Status rd_t(nbt::app::Diag&d,uint8_t ecu,
    uint16_t did,uint8_t*buf,size_t*n,unsigned timeout_ms){
  uint8_t uds[3]={0x22,(uint8_t)(did>>8),(uint8_t)did};
  uint8_t ans[80]; size_t got=0; *n=0;
  nbt::app::Diag::Status st=d.request(ecu,uds,3,ans,sizeof ans,&got,
                                      timeout_ms);
  if(st!=nbt::app::Diag::kOk) return st;
  if(got>=3&&ans[0]==0x7F) return nbt::app::Diag::kOk;
  if(got<3||ans[0]!=0x62||ans[1]!=(uint8_t)(did>>8)||ans[2]!=(uint8_t)did)
    return nbt::app::Diag::kMalformed;
  size_t m=got-3; if(m>64)m=64; memcpy(buf,ans+3,m); *n=m;
  return nbt::app::Diag::kOk; }
static bool rd(nbt::app::Diag&d,uint8_t ecu,uint16_t did,uint8_t*buf,
               size_t*n,unsigned timeout_ms=500){
  return rd_t(d,ecu,did,buf,n,timeout_ms)==nbt::app::Diag::kOk&&*n>0; }
// Presence probe (RPM DID): diag kOk (even an NRC, size 0) proves the
// ECU answered; timeout/no-route is a miss; anything else (busy,
// refused, no channel) is inconclusive. 1 / -1 / 0 for DmeDetector.
static int probe(nbt::app::Diag&d,uint8_t ecu,uint8_t*buf,size_t*n){
  nbt::app::Diag::Status st=rd_t(d,ecu,0x4000,buf,n,300);
  if(st==nbt::app::Diag::kOk) return 1;
  if(st==nbt::app::Diag::kTimeout||st==nbt::app::Diag::kNoRoute)
    return -1;
  return 0; }
static volatile int g_cd_rpm_changes=0;
static void poll_car_data(nbt::app::CarData&car,uint64_t t){
  // Names declared --bridge-cds (release/package.args), nf-gauges route.
  // driving.mode is NOT read: {"error":401} on this car, unused.
  // Gear logged only on an actual gear change (bridge sequence bumps
  // every read and flooded the log). Temperatures at 1 Hz.
  static const char*kNames[4]={"engine.RPMSpeed","engine.temperature",
    "driving.speedActual","driving.gear"};
  static char last[4][201]; static uint64_t last_temp=0;
  static int last_gear_code=-999;
  for(int i=0;i<4;i++){ char v[201]; uint64_t seq=0;
    if(i==1&&t-last_temp<1000) continue;
    if((i==2||i==3)&&t%100>=50) continue;  // speed/gear 10 Hz, RPM 20 Hz
    if(!car.read(kNames[i],v,sizeof v,&seq)) continue;
    if(i==1) last_temp=t;
    bool changed=strcmp(v,last[i])!=0;
    if(changed){ snprintf(last[i],sizeof last[i],"%s",v);
      if(i==0) g_cd_rpm_changes++; }
    // RPM/speed timestamp only on real change: refreshing at_ms on
    // an unchanged CDS value hid stalls and flipped sources.
    if((i==0||i==2)&&!changed) continue;
    pthread_mutex_lock(&g_mu);
    switch(i){
      case 0: g_state.cd_rpm=dec_cd_rpm(v,t); break;
      case 1: g_state.cd_coolant=dec_cd_temp(v,"engine",t);
              g_state.cd_oil=dec_cd_temp(v,"oil",t); break;
      case 2: g_state.speed=dec_cd_speed(v,t); break;
      case 3: g_state.gear=dec_cd_gear(v,t);
              if(g_state.gear.valid&&
                 g_state.gear.raw_code!=last_gear_code){
                last_gear_code=g_state.gear.raw_code;
                nbt::app::log_info("car-data driving.gear raw='%s'",v); }
              break;
    }
    pthread_mutex_unlock(&g_mu); } }

// Car-data on its own thread at 10 Hz (page-poll build): speed/gear/
// RPM are the shown values on FULL/GEAR/RPM/LAUNCH, and the launch
// timer feeds from them every render frame. File-backed cheap reads
// (~1 ms car log), decoupled from diag latency (~113 ms/req).
static void* car_data_thread(void*){
  nbt::app::CarData car; const bool car_ok=car.init();
  pthread_mutex_lock(&g_mu); g_state.car_data_ok=car_ok;
  pthread_mutex_unlock(&g_mu);
  nbt::app::log_info("mdeck-shift car-data %s (20 Hz thread)",
    car_ok?"ready":"unavailable");
  while(g_run){
    uint64_t t=nbt::app::monotonic_ms();
    if(car_ok) poll_car_data(car,t);
    uint64_t el=nbt::app::monotonic_ms()-t;
    if(el<50) usleep((useconds_t)(50-el)*1000); } // 20 Hz CDS RPM
  return NULL; }

// Page-aware diag polling (0.3.6). 0.3.5 car log: ~244 ms cycle,
// diag avg 113 ms x2 req (temp+RPM batch per bank every cycle, even
// on pages showing no temps). Now only shown values are polled:
//  WARM-UP: oil+coolant batch per bank back-to-back (~226 ms,
//    ~4.4 Hz temps; was alternating oil/coolant ~2 Hz each),
//    trans every 8th cycle.
//  FULL/GEAR: R/L diag RPM pill at 2 Hz; big RPM is car-data 10 Hz.
//  RPM/LAUNCH/menu: diag 1 Hz presence/fallback only.
// Twin diag ceiling is 2 req x ~113 ms; single-DME warm ~8.8 Hz.
static void* poll_thread(void*){
  nbt::app::Diag diag; const bool diag_ok=diag.init();
  pthread_mutex_lock(&g_mu); g_state.diag_ok=diag_ok;
  pthread_mutex_unlock(&g_mu);
  nbt::app::log_info("mdeck-shift diag %s (page-aware)",
    diag_ok?"ready":"unavailable");
  uint8_t buf[64]; size_t n=0;
  AlternatingReply prior;
  RetryDelay retries[2]; DmeDetector det; uint64_t last_probe[2]={0,0};
  int level[2]={1,1}; int reject_streak[2]={0,0};
  int timeout_streak[2]={0,0}; uint64_t level_changed[2]={0,0};
  uint64_t cycle=0; uint64_t last_diag=0;
  uint64_t stat_at=0; int stat_cycles=0; // set on first cycle
  uint64_t stat_cycle_ms=0,stat_max_ms=0;
  int stat_diag_reqs=0; uint64_t stat_diag_ms=0;
  while(g_run){
    int mode=g_mode_poll;
    int interval=shift_diag_interval_ms(mode,g_menu_open_poll);
    uint64_t now=nbt::app::monotonic_ms();
    if(interval>0&&mode!=kPageWarm&&!g_menu_open_poll){
      pthread_mutex_lock(&g_mu); bool cd_fresh=
        fresh_window(g_state.cd_rpm,now,1000); pthread_mutex_unlock(&g_mu);
      if(!cd_fresh) interval=0; }  // CDS dead: diag fallback continuous
    if(interval>0&&last_diag&&now-last_diag<(uint64_t)interval){
      usleep(20000); continue; }  // CDS primary; diag at pace
    uint64_t t=now; last_diag=t; cycle++;
    bool warm=(mode==kPageWarm&&!g_menu_open_poll);
    bool skip_bank[2]={false,false}; int res[2]={0,0};
    bool probed[2]={false,false};
    if(diag_ok){
      for(int b=0;b<2;b++){
        if(!warm&&g_dme_mode!=kDmeSingle&&b!=(int)((cycle-1)%2))
          continue;  // alternate banks: 1 diag req/cycle, halved load
        if(g_dme_mode==kDmeSingle&&b==1){ skip_bank[b]=true; continue; }
        if(det.presence[b]==kDmeAbsent&&g_dme_mode!=kDmeTwin&&
           t-last_probe[b]<kDmeReprobeMs){ skip_bank[b]=true; continue; }
        if(!g_run || !retries[b].ready(nbt::app::monotonic_ms())) {
          skip_bank[b]=true; continue;
        }
        last_probe[b]=t; probed[b]=true;
        uint64_t t0=nbt::app::monotonic_ms();
        if(warm&&level[b]>0){
          // Oil + coolant in one request per bank.
          DidSpec specs[2]={{0x5822,1},{0x4300,2}};
          uint8_t uds[5]={0x22,0x58,0x22,0x43,0x00};
          uint8_t ans[160]; size_t got=0;
          nbt::app::Diag::Status st=diag.request(bank_ecu(b),uds,5,
            ans,sizeof ans,&got,400);
          int r;
          if(st==nbt::app::Diag::kTimeout||
             st==nbt::app::Diag::kNoRoute) r=-1;
          else if(st!=nbt::app::Diag::kOk) r=-2;
          else if(got>=1&&ans[0]==0x7F) r=0;
          else { size_t offs[2],lens[2];
            if(!parse_multi_did(ans,got,specs,2,offs,lens)) r=0;
            else { r=1; uint64_t done=nbt::app::monotonic_ms();
              Reading o=dec_oil_temp(ans+offs[0],lens[0],done);
              if(o.valid) put(b,1,o);
              Reading c=dec_coolant(ans+offs[1],lens[1],done);
              if(c.valid) put(b,2,c); } }
          res[b]=r==1||r==0?1:(r==-1?-1:0);
          if(r==1){ reject_streak[b]=0; timeout_streak[b]=0; }
          else if(r==0){ timeout_streak[b]=0;
            if(++reject_streak[b]>=2&&level[b]>0){
              level[b]=0; reject_streak[b]=0; level_changed[b]=t;
              nbt::app::log_info("dme %02x multi-did rejected, "
                "single reads",bank_ecu(b)); } }
          else if(r==-1){
            if(++timeout_streak[b]>=4&&level[b]>0){
              level[b]=0; timeout_streak[b]=0; level_changed[b]=t;
              nbt::app::log_info("dme %02x multi-did timeouts, "
                "single reads",bank_ecu(b)); } }
        } else if(warm){
          // Single-read fallback: alternate oil/coolant per bank.
          bool oil=(cycle+b)%2==0;
          if(rd(diag,bank_ecu(b),oil?0x5822:0x4300,buf,&n,400)){
            res[b]=1;
            Reading r=oil?dec_oil_temp(buf,n,nbt::app::monotonic_ms())
                         :dec_coolant(buf,n,nbt::app::monotonic_ms());
            if(r.valid) put(b,oil?1:2,r);
          } else res[b]=-1;
          if(res[b]>0&&t-level_changed[b]>=30000){
            level[b]=1; level_changed[b]=t;
            nbt::app::log_info("dme %02x multi-did re-probe",
                               bank_ecu(b)); }
        } else {
          // Non-warm pages: diag RPM only (R/L pill, presence,
          // fallback if car-data dies). No temps polled.
          int pr=probe(diag,bank_ecu(b),buf,&n);
          res[b]=pr;
          if(pr>0&&n>0)
            put(b,-1,dec_rpm_4000(buf,n,nbt::app::monotonic_ms())); }
        stat_diag_reqs++; stat_diag_ms+=
          nbt::app::monotonic_ms()-t0;
      }
      for(int b=0;b<2;b++) if(probed[b]){
        retries[b].result(res[b], nbt::app::monotonic_ms());
        bool other=(probed[1-b]&&res[1-b]>0) ||
                   (!warm && g_dme_mode==kDmeAuto && prior.paired(b,t));
        if(det.feed(b,res[b],other))
          nbt::app::log_info("dme %02x presence=%s (mode=%s)",
            bank_ecu(b),det.presence[b]==kDmeAbsent?"absent":
            (det.presence[b]==kDmePresent?"present":"unknown"),
            dme_mode_key(g_dme_mode)); }
      const int bank=int((cycle-1)%2);
      prior.finish(bank,!warm && g_dme_mode==kDmeAuto && probed[bank]?res[bank]:0,
                   nbt::app::monotonic_ms());
      pthread_mutex_lock(&g_mu);
      g_state.dme_presence[0]=det.presence[0];
      g_state.dme_presence[1]=det.presence[1];
      pthread_mutex_unlock(&g_mu);
      for(int b=0;b<2;b++)
        if(skip_bank[b]&&(det.presence[b]==kDmeAbsent||
                          g_dme_mode==kDmeSingle)){
          Reading inv; inv.at_ms=t; put(b,-1,inv);
          put(b,1,inv); put(b,2,inv); }
      // Trans temp only on WARM-UP, every 8th warm cycle.
      if(warm&&cycle%8==0){
        uint64_t t0=nbt::app::monotonic_ms();
        if(rd(diag,0x18,0x6000,buf,&n,500)){
          Reading r=dec_trans_temp(buf,n,nbt::app::monotonic_ms());
          if(r.valid) put(0,99,r); }
        stat_diag_reqs++; stat_diag_ms+=
          nbt::app::monotonic_ms()-t0; }
    }
    uint64_t elapsed=nbt::app::monotonic_ms()-t;
    stat_cycles++; stat_cycle_ms+=elapsed;
    if(elapsed>stat_max_ms) stat_max_ms=elapsed;
    if(!stat_at) stat_at=t;
    if(t-stat_at>=30000&&stat_cycles>0){
      nbt::app::log_info("poll: %d cycles/%llus avg %llums max %llums "
        "diag %d req avg %llums multi %d/%d mode %s "
        "cd-rpm-changes %d",
        stat_cycles,(unsigned long long)((t-stat_at)/1000),
        (unsigned long long)(stat_cycle_ms/stat_cycles),
        (unsigned long long)stat_max_ms,stat_diag_reqs,
        (unsigned long long)(stat_diag_reqs?
          stat_diag_ms/stat_diag_reqs:0),
        level[0],level[1],mode_name(mode),g_cd_rpm_changes);
      stat_at=t; stat_cycles=0; stat_cycle_ms=0; stat_max_ms=0;
      stat_diag_reqs=0; stat_diag_ms=0; g_cd_rpm_changes=0; }
    if(diag_ok&&probed[0]&&probed[1]&&res[0]<=0&&res[1]<=0&&g_dme_mode!=kDmeSingle&&
       !skip_bank[0]&&!skip_bank[1])
      usleep(500000);  // both DMEs silent: back off
    else if(elapsed<100) usleep((useconds_t)(100-elapsed)*1000); } // pace: max ~10 diag cycles/s, 30fps render unchanged
  diag.cancel(); return NULL; }
static const char* kVS="attribute vec2 p;varying vec2 v;void main(){v=p*0.5+0.5;gl_Position=vec4(p,0.,1.);}";
static const char* kFS="precision mediump float;varying vec2 v;uniform sampler2D t;"
 "void main(){gl_FragColor=texture2D(t,vec2(v.x,1.0-v.y));}";
static GLuint shader(GLenum ty,const char*src){ GLuint s=glCreateShader(ty);
  glShaderSource(s,1,&src,NULL); glCompileShader(s);
  GLint ok=0; glGetShaderiv(s,GL_COMPILE_STATUS,&ok);
  nbt::app::log_info("shader type=0x%x compile=%d glerr=0x%x",ty,ok,glGetError());
  return s; }
int main(int argc,char**argv){
  nbt::app::log_init("mdeck-shift");
  nbt::app::log_info("mdeck-shift v%s bridge=1.20 touch=optional "
    "status+live-settings declared",kVersion);
  nbt::app::Lifecycle lc; if(int rc=lc.init(argc,argv)) return rc;
  nbt::app::log_install_crash_handlers();
  if (lc.is_check_mode()) {
    // Manager verifies a live lease and heartbeats until it stops this check.
    // Keep check mode free of display, diagnostic and vehicle I/O.
    if (!lc.send_ready()) return 1;
    while (!lc.stopping()) {
      lc.tick(nbt::app::monotonic_ms(), NULL, NULL);
      usleep(50000);
    }
    lc.close_fds();
    return 0;
  }
  load_settings(lc.data_dir());
  if(lc.data_dir()&&lc.data_dir()[0])
    snprintf(g_live_path,sizeof g_live_path,"%s/live_applied.txt",
             lc.data_dir());
  apply_live_settings(lc,true);  // phone edits while closed; OPTIONS kept
  bool sim=false;
#ifdef MDECK_SIM
  for(int i=1;i<argc;i++) if(!strcmp(argv[i],"--sim")) sim=true;
  if(sim) g_state=sim_shift();
#endif  // car build: no --sim, no mock data (sim is a separate desktop build)
  nbt::app::VideoEgl video; nbt::app::VideoConfig cfg={"MDeck Shift",1440,540};
  if(lc.is_user_mode() && !video.init(lc.surface_id(),&cfg)) return 1;
  if(!lc.send_ready()) return 1;
  pthread_t th; bool have_th=false;
  pthread_t cdth; bool have_cd=false;
  if(!sim && lc.is_user_mode()){
    have_th=pthread_create(&th,NULL,poll_thread,NULL)==0;
    have_cd=pthread_create(&cdth,NULL,car_data_thread,NULL)==0;
    if(!have_th) nbt::app::log_info("WARNING diag poll thread failed to start");
    if(!have_cd) nbt::app::log_info("WARNING car-data thread failed to start"); }
  // Heartbeat: Beat keeps the manager heartbeat up (250 ms thread, max
  // 30 s) while GL shader compile/link blocks the main loop after
  // send_ready(); the frame loop itself ticks every frame and diag
  // polling is on a worker thread, so no other Beat is needed.
  nbt::app::Lifecycle::Beat* beat=new nbt::app::Lifecycle::Beat(lc);
  GLuint prog=glCreateProgram();
  glAttachShader(prog,shader(GL_VERTEX_SHADER,kVS));
  glAttachShader(prog,shader(GL_FRAGMENT_SHADER,kFS));
  glLinkProgram(prog); { GLint ok=0; glGetProgramiv(prog,GL_LINK_STATUS,&ok); nbt::app::log_info("program link=%d glerr=0x%x",ok,glGetError()); } glUseProgram(prog);
  GLuint tex; glGenTextures(1,&tex); glBindTexture(GL_TEXTURE_2D,tex);
  glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
  /* 1440x540 is NPOT: GLES2 requires clamp-to-edge or texture is incomplete (black) */
  glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
  glTexImage2D(GL_TEXTURE_2D,0,GL_RGB,1440,540,0,GL_RGB,GL_UNSIGNED_BYTE,NULL); // alloc once
  delete beat; beat=NULL;  // GL setup done; frame loop ticks from here
  static FB fb; g_lc=&lc;
  nbt::controller::Input ctrl; nbt::touch::Pointer touch;
  nbt::app::log_info("input fds controller=%d touch=%d caps=%s",lc.controller_fd(),lc.touch_fd(),lc.bridge_caps());
  if(lc.touch_fd()<0)  // touch is OPTIONAL (bridge 1.20 package): the
    // manager may launch without it; controller (wheel/push/tilt/OPTION/
    // Back/Menu) is the full fallback, nothing touch-only is required.
    nbt::app::log_info("touch unavailable: touch_fd=-1 caps=%s "
      "(optional grant missing; controller fallback active)",
      lc.bridge_caps());
  ShiftSmooth smooth; uint64_t frame_stat_at=0; int frame_count=0;
  uint64_t frame_ms_sum=0; uint64_t frame_ms_max=0;
  uint64_t next_frame=0;
  while(!lc.stopping()){
    uint64_t frame_start=nbt::app::monotonic_ms();
    uint64_t now=frame_start; lc.tick(now,NULL,NULL); save_poll(); // heartbeat before swap
    nbt::app::HostEvent ev; while(video.poll_event(&ev)){
      bool was_open=g_ui.menu_open;
      if(ev.type==nbt::app::HostEvent::kClose) lc.request_stop();
      if(ev.type==nbt::app::HostEvent::kKeyDown && ev.key=='q') lc.request_stop();
      if(ev.type==nbt::app::HostEvent::kKeyDown && ev.key==nbt::app::kHostKeyEscape){
        UiAction a=ui_back(g_ui);
        if(a==kUiExitApp) lc.request_stop();
        else if(a==kUiChanged) save_settings(); }  // close: toast below
      if(ev.type==nbt::app::HostEvent::kKeyDown && ev.key=='o') ui_option_key(g_ui);
      if(ev.type==nbt::app::HostEvent::kKeyDown && ev.key=='\r'){
        UiAction a=ui_push(g_ui); if(a==kUiChanged) save_settings(); }
      if(ev.type==nbt::app::HostEvent::kKeyDown && ev.key==' '){
        if(ui_wheel(g_ui,1)) save_settings(); }
      toast_if_menu_closed(was_open); }
    if(lc.controller_fd()>=0) ctrl.poll(lc.controller_fd(),on_controller,NULL);
    if(lc.touch_fd()>=0) touch.poll(lc.touch_fd(),1440,540,on_touch,NULL);
    g_mode_poll=g_ui.set.mode; g_menu_open_poll=g_ui.menu_open;
    State snap; pthread_mutex_lock(&g_mu); snap=g_state; pthread_mutex_unlock(&g_mu);
    // Launch timer fed every frame from fresh car-data speed; a new
    // persisted best saves silently (no toast mid-run).
    if(launch_feed(g_ui.launch,g_ui.set,fresh(snap.speed,now),
                   snap.speed.value,now)){
      nbt::app::log_info("launch: new best saved");
      save_settings(false); }
    { State disp=g_ui.menu_open?snap:smooth.apply(snap,now);
      render_shift(fb,disp,now,g_ui,&snap); }
    glViewport(0,0,video.window_width(),video.window_height());
    glTexSubImage2D(GL_TEXTURE_2D,0,0,0,FB::W,FB::H,GL_RGB,GL_UNSIGNED_BYTE,fb.px);
    float quad[]={-1,-1,1,-1,-1,1,1,1};
    GLint loc=glGetAttribLocation(prog,"p");
    glEnableVertexAttribArray(loc); glVertexAttribPointer(loc,2,GL_FLOAT,GL_FALSE,0,quad);
    glDrawArrays(GL_TRIANGLE_STRIP,0,4); video.swap();
    // Status capability: <=24-char line, tick() sends at most 1 Hz and
    // reloads live-settings; apply phone edits the frame they arrive.
    float rpm=0; bool from_cd=false; int sb=0;
    bool single=single_dme_layout(g_ui.set.dme_mode,snap,&sb);
    bool rpm_ok=effective_rpm_fast(snap,now,&rpm,&from_cd,single?sb:-1);
    char gear[8]; gear_text(gear,sizeof gear,snap.gear);
    if(!snap.gear.valid||!fresh_gear(snap.gear,now))
      snprintf(gear,sizeof gear,"--");
    char status[32];
    format_status(status,sizeof status,rpm_ok,rpm,gear,g_ui.set.shift_rpm);
    bool changed=false; lc.tick(now,status,&changed);
    if(changed){ nbt::app::log_info("live-settings changed");
      apply_live_settings(lc,false); }
    // 30 fps cap pacing: sleep only the frame remainder
    // (was fixed 40 ms after render -- choppy dials).
    { uint64_t el=nbt::app::monotonic_ms()-frame_start;
      if(!frame_stat_at) frame_stat_at=frame_start;  // skip startup frame
      else { frame_count++; frame_ms_sum+=el;
        if(el>frame_ms_max) frame_ms_max=el;
        if(frame_start-frame_stat_at>=30000&&frame_count>0){
          nbt::app::log_info("frame: %d frames/%llus render avg %llums "
            "max %llums (30fps cap)",frame_count,
            (unsigned long long)((frame_start-frame_stat_at)/1000),
            (unsigned long long)(frame_ms_sum/frame_count),
            (unsigned long long)frame_ms_max);
          frame_stat_at=frame_start; frame_count=0; frame_ms_sum=0;
          frame_ms_max=0; } }
      if(!next_frame) next_frame=frame_start+33; else next_frame+=33;
      uint64_t done=nbt::app::monotonic_ms();
      if(next_frame>done) usleep((useconds_t)(next_frame-done)*1000);
      else next_frame=done; } } // 30fps deadline, no catch-up burst
  g_run=false; { nbt::app::Lifecycle::Beat beat(lc);
    if(have_th) pthread_join(th,NULL); if(have_cd) pthread_join(cdth,NULL);
    if(g_save_pending) nbt::app::log_info("settings: final write %s",
      g_writer.finish(NULL,NULL)?"saved":"FAILED"); }
  video.shutdown(); lc.close_fds(); return 0; }
