#pragma once
#include "render.hpp"
#include "settings.hpp"
namespace mdeck {
// Original MDeck bars (render.hpp mdeck_mark) on every screen.
// Dial geometry (enlarged/thickened). FULL arcs 140->158,
// RPM-page arc 168->184, warm-up twins 88->97, trans 104->112.
static const float kFullArcRad=158, kRpmArcRad=184;
static const float kWarmDialRad=97, kWarmTransRad=112;
// Thick 7px open arc (270 deg, gap at bottom; enlarged +
// thicken dials), bold ticks + numerals inside, generous padding:
// text never touches the arc. No needle, OEM digital.
inline void open_arc(FB&f,float cx,float cy,float rad,float frac,bool valid,
                     Col col,int tick_steps,const char*const*nums,int nnums){
  const float a0=2.356f,a1=2.356f+4.712f;
  for(int i=0;i<=tick_steps;i++){ float a=a0+(a1-a0)*i/tick_steps;
    bool major=(i%5==0); float r1=rad-14,r0=r1-(major?14:8);
    line(f,cx+r0*cosf(a),cy+r0*sinf(a),cx+r1*cosf(a),cy+r1*sinf(a),
         major?2.8f:1.9f,kMuted,major?0.50f:0.30f); }
  arc(f,cx,cy,rad,7,a0,a1,kTrack,0.95f);
  if(valid&&frac>0){ float t=frac>1?1:frac;
    arc(f,cx,cy,rad,16,a0,a0+(a1-a0)*t,col,0.14f);   // glow
    arc(f,cx,cy,rad,7,a0,a0+(a1-a0)*t,col);          // thick value arc
    float ea=a0+(a1-a0)*t;
    disc(f,cx+rad*cosf(ea),cy+rad*sinf(ea),3.5f,col,0.95f); }
  for(int i=0;i<nnums;i++){ float a=a0+(a1-a0)*i/(nnums-1);
    text_c(f,cx+(rad-46)*cosf(a),cy+(rad-46)*sinf(a)-8,nums[i],15,kFaint); } }
// Converging shift lights: outer pairs first, blue -> amber -> crimson
// toward the centre. 16 thin segments, 8 pairs, higher bank drives them.
inline void shift_strip(FB&f,float hi,bool rpm_valid,int shift_rpm,
                        bool flash){
  int lamps=shift_lamps(hi,(float)shift_rpm,12);
  int pairs=(lamps*8+6)/12; if(pairs>8)pairs=8;
  (void)rpm_valid;
  for(int i=0;i<16;i++){
    int p=i<8?i:15-i;  // 0 = outermost pair, 7 = centre pair
    Col c=flash?kRed:(p<4?lerp_col(kIceLite,kIce,p/3.0f)
                      :(p<6?kAmber:kRed));
    bool on=flash||p<pairs;
    float x=210+i*64.4f;
    if(on) rrect(f,x-3,69,60,16,8,c,0.20f);
    rrect(f,x,72,54,10,5,on?c:kBorder,on?1:0.95f);
    if(!on) rrect(f,x+1,73,52,8,4,kFace,0.9f); } }

// Display smoothing state (main thread only). apply() returns the
// State to draw; render_shift also takes the raw State so shift
// lamps/flash react the sample RPM crosses, never the smoothed dial.
struct ShiftSmooth {
  CritDamp bank_rpm[2], cd_rpm, speed, oil[2], coolant[2], trans;
  State apply(const State&raw,uint64_t now){
    State d=raw;
    for(int b=0;b<2;b++){
      d.bank[b].rpm=smooth_reading(bank_rpm[b],raw.bank[b].rpm,
                                   fresh(raw.bank[b].rpm,now),now,50);
      d.bank[b].ch[1]=smooth_reading(oil[b],raw.bank[b].ch[1],
                                     fresh_slow(raw.bank[b].ch[1],now),
                                     now,300);
      d.bank[b].ch[2]=smooth_reading(coolant[b],raw.bank[b].ch[2],
                                     fresh_slow(raw.bank[b].ch[2],now),
                                     now,300); }
    d.cd_rpm=smooth_reading(cd_rpm,raw.cd_rpm,
                            fresh_window(raw.cd_rpm,now,1000),now,50);
    d.speed=smooth_reading(speed,raw.speed,fresh(raw.speed,now),now,90);
    d.trans=smooth_reading(trans,raw.trans,fresh_slow(raw.trans,now),
                           now,300);
    return d; } };

// Shared live values for every page.
struct Live { float rr,lr,hi,hi_raw; bool rpm_valid,rpm_cd,flash,spd_valid,gear_valid;
  bool single; int sb; };  // single-DME layout + the DME it shows
inline Live live_of(const State&s,const Settings&set,uint64_t now_ms){
  Live L; L.rr=fresh(s.bank[0].rpm,now_ms)?s.bank[0].rpm.value:0;
  L.lr=fresh(s.bank[1].rpm,now_ms)?s.bank[1].rpm.value:0;
  L.single=single_dme_layout(set.dme_mode,s,&L.sb);
  // Twin: higher bank, never averaged. Single: that DME only.
  // Car-data RPM fallback only when no shown bank is fresh/valid.
  L.hi=0; L.rpm_cd=false;
  L.rpm_valid=effective_rpm_fast(s,now_ms,&L.hi,&L.rpm_cd,
                                 L.single?L.sb:-1);
  L.hi_raw=L.hi;
  L.flash=L.rpm_valid&&shift_flash(L.hi,L.hi,(float)set.shift_rpm,now_ms);
  L.spd_valid=fresh(s.speed,now_ms);
  L.gear_valid=fresh_gear(s.gear,now_ms); return L; }
inline void rpm_pill(FB&f,float cx,float cy,const State&s,const Live&L,
                     uint64_t now_ms,const Settings&set){
  char b[48];  // twin banks stay visible, never merged
  bool diag_banks=fresh(s.bank[0].rpm,now_ms)||
                  fresh(s.bank[1].rpm,now_ms);
  if(L.rpm_cd&&!diag_banks)
    snprintf(b,sizeof b,"CAR DATA RPM %.0f",L.hi);
  else if(L.single) snprintf(b,sizeof b,"SINGLE DME%s",
    set.dme_mode==kDmeAuto?" \xC2\xB7 AUTO":"");
  else { char rb[12],lb[12];
    if(fresh(s.bank[0].rpm,now_ms))snprintf(rb,sizeof rb,"%.0f",L.rr);
    else snprintf(rb,sizeof rb,"--");
    if(fresh(s.bank[1].rpm,now_ms))snprintf(lb,sizeof lb,"%.0f",L.lr);
    else snprintf(lb,sizeof lb,"--");
    snprintf(b,sizeof b,"R %s · L %s",rb,lb); }
  pill(f,cx,cy,b,15,(L.rpm_cd&&!diag_banks)?kAmber:kMuted,kBorderSoft,1.5f); }
inline void speed_pill(FB&f,float cx,float cy,const State&s,
                       const Settings&set,const Live&L){
  char b[48];
  if(L.spd_valid) snprintf(b,sizeof b,"SPEED %.0f %s",
    display_speed(s.speed.value,set.units),units_name(set.units));
  else snprintf(b,sizeof b,"NO CAR DATA");
  pill(f,cx,cy,b,15,L.spd_valid?kMuted:kAmber,kBorderSoft,1.5f); }

// ---- page FULL: speed arc | gear card | RPM arc (original layout) ----
inline void page_full(FB&f,const State&s,const Settings&set,const Live&L,
                      uint64_t now_ms){
  // Left: speed from iDrive car data driving.speedActual, shown in the
  // chosen unit (km/h confirmed by Moe 2026-12-17).
  static const char*kmh_nums[]={"0","50","100","150","200"};
  static const char*mph_nums[]={"0","40","80","120","160"};
  float disp=display_speed(s.speed.value,set.units);
  open_arc(f,330,302,kFullArcRad,L.spd_valid?disp/speed_scale_max(set.units):0,
           L.spd_valid,kIceLite,20,set.units==kMph?mph_nums:kmh_nums,5);
  text_c(f,330,214,"SPEED",18,kMuted,6);
  if(L.spd_valid){ char b[16];
    snprintf(b,sizeof b,"%.0f",disp); text_c(f,330,246,b,84,kWhite); }
  else dashes(f,330,282,34,9,kFaint);
  text_c(f,330,340,units_name(set.units),18,kMuted,5);
  if(!L.spd_valid)
    pill(f,330,468,"NO CAR DATA",15,kAmber,kBorderSoft,1.5f);
#ifdef MDECK_SIM
  else if(s.sim) pill(f,330,468,"SIM LAYOUT",15,kFaint,kBorderSoft,1.5f);
#endif
  else { char pb[32]; snprintf(pb,sizeof pb,"CAR DATA \xC2\xB7 %s",
           set.units==kMph?"MPH":"KM/H");
         pill(f,330,468,pb,15,kFaint,kBorderSoft,1.5f); }
  // Right: RPM (higher bank); amber zone tracks the shift point
  // (shift-300 .. shift+400, crimson above; 6500-7200 at the default).
  static const char*rpm_nums[]={"0","4","8"};
  Col rc=L.hi_raw>=set.shift_rpm?kRed:kIceLite;  // amber is tick zone only
  // Single-DME: one large RPM dial (184, clear of the gear card).
  float rrad=L.single?kRpmArcRad:kFullArcRad;
  open_arc(f,1110,302,rrad,L.rpm_valid?L.hi/8000.0f:0,L.rpm_valid,rc,20,
           rpm_nums,3);
  { const float a0=2.356f,span=4.712f;
    float z0=(set.shift_rpm-300)/8000.0f,z1=(set.shift_rpm+400)/8000.0f;
    arc(f,1110,302,rrad+11,5,a0+span*z0,a0+span*z1,kAmber,0.9f);
    arc(f,1110,302,rrad+11,5,a0+span*z1,a0+span,kRed,0.9f); }
  text_c(f,1110,214,"RPM",18,kMuted,6);
  if(L.rpm_valid){ char b[16];
    snprintf(b,sizeof b,"%.0f",L.hi); text_c(f,1110,246,b,84,kWhite); }
  else dashes(f,1110,282,34,9,kFaint);
  text_c(f,1110,340,"x1000",15,kFaint,3);
  rpm_pill(f,1110,468,s,L,now_ms,set);
  // Centre: gear in a thin 1px bezel. P/R/N shown plainly, no warnings.
  card(f,570,140,300,300,L.flash?kRed:kBorder,L.flash?0.95f:1);
  text_c(f,720,168,"GEAR",18,kMuted,8);
  if(L.gear_valid){ char g[8]; gear_text(g,sizeof g,s.gear);
    text_c(f,720,206,g,200,kWhite); }
  else dashes(f,720,282,52,12,kFaint);
  if(L.flash) pill(f,720,402,"SHIFT",18,kRed,kRed,6);
  else if(!L.gear_valid)
    pill(f,720,402,"NO CAR DATA",15,kAmber,kBorderSoft,1.5f);
  else mdeck_mark(f,709,394,18); }

// ---- page GEAR: giant gear, speed/RPM pills under it ----
inline void page_gear(FB&f,const State&s,const Settings&set,const Live&L,
                      uint64_t now_ms){
  text_c(f,720,118,"GEAR",18,kMuted,8);
  if(L.gear_valid){ char g[8]; gear_text(g,sizeof g,s.gear);
    text_c(f,720,146,g,260,kWhite); }
  else dashes(f,720,272,64,14,kFaint);
  if(L.flash) pill(f,720,428,"SHIFT",18,kRed,kRed,6);
  else if(!L.gear_valid)
    pill(f,720,428,"NO CAR DATA",15,kAmber,kBorderSoft,1.5f);
  else mdeck_mark(f,709,420,18);
  speed_pill(f,330,468,s,set,L);
  rpm_pill(f,1110,468,s,L,now_ms,set); }

// ---- page RPM: one big RPM arc, gear + speed pills under it ----
inline void page_rpm(FB&f,const State&s,const Settings&set,const Live&L,
                     uint64_t now_ms){
  static const char*rpm_nums[]={"0","2","4","6","8"};
  Col rc=L.hi_raw>=set.shift_rpm?kRed:kIceLite;
  open_arc(f,720,290,kRpmArcRad,L.rpm_valid?L.hi/8000.0f:0,L.rpm_valid,rc,40,
           rpm_nums,5);
  { const float a0=2.356f,span=4.712f;
    float z0=(set.shift_rpm-300)/8000.0f,z1=(set.shift_rpm+400)/8000.0f;
    arc(f,720,290,kRpmArcRad+11,5,a0+span*z0,a0+span*z1,kAmber,0.9f);
    arc(f,720,290,kRpmArcRad+11,5,a0+span*z1,a0+span,kRed,0.9f); }
  text_c(f,720,196,"RPM",18,kMuted,6);
  if(L.rpm_valid){ char b[16];
    snprintf(b,sizeof b,"%.0f",L.hi); text_c(f,720,224,b,96,kWhite); }
  else dashes(f,720,268,40,10,kFaint);
  char b[48];
  snprintf(b,sizeof b,"SHIFT AT %d",set.shift_rpm);
  pill(f,720,352,b,15,L.flash?kRed:kFaint,L.flash?kRed:kBorderSoft,2);
  if(L.single){ char sb2[32];
    snprintf(sb2,sizeof sb2,"SINGLE DME%s",
             set.dme_mode==kDmeAuto?" \xC2\xB7 AUTO":"");
    pill(f,720,418,sb2,15,kMuted,kBorderSoft,1.5f); }
  { char g[8]; gear_text(g,sizeof g,s.gear);
    char gb[24]; snprintf(gb,sizeof gb,"GEAR %s",L.gear_valid?g:"--");
    pill(f,330,468,gb,15,L.gear_valid?kMuted:kAmber,kBorderSoft,1.5f); }
  speed_pill(f,1110,468,s,set,L); }

// ---- page LAUNCH: sprint timer, splits + records (MLaunch merge) ----
// Timer card left, splits card right, dashboard cards like Gauges.
// Push or tap ARM at a standstill; clock/splits from car-data speed
// (km/h; still an estimate, not GPS). No park warning: standstill is the gate.
inline void fmt_time(char*buf,size_t n,int ms){
  if(ms<=0) snprintf(buf,n,"--.--");
  else snprintf(buf,n,"%d.%02d",ms/1000,(ms%1000)/10); }
inline void page_launch(FB&f,const State&s,const Settings&set,
                        const Live&L,uint64_t now_ms,const UiState&u){
  const LaunchState&ln=u.launch;
  card(f,38,104,602,352);
  card(f,676,104,726,352);
  text_c(f,339,128,"SPRINT TIMER",22,kWhite,6);
  text_c(f,1039,128,"SPLITS",22,kWhite,6);
  text_c(f,1039,156,"KM/H · BEST",15,kFaint,3);
  // Status lamps: STOPPED / ARMED / GO (tree, simplified to state).
  static const char*lamp_labels[3]={"STOPPED","ARMED","GO"};
  bool stopped=ln.last_valid&&ln.last_kmh<=2.0f;
  bool lamp_on[3]={stopped,ln.phase==kLaunchReady,
                   ln.phase==kLaunchRunning};
  Col lamp_col[3]={kIceLite,kAmber,kRed};
  for(int i=0;i<3;i++){ float cx=339+(i-1)*170;
    disc(f,cx,196,17,lamp_col[i],lamp_on[i]?0.22f:0.05f);
    disc(f,cx,196,10,lamp_on[i]?lamp_col[i]:kBorderSoft,
         lamp_on[i]?1:0.8f);
    text_c(f,cx,218,lamp_labels[i],15,lamp_on[i]?kWhite:kFaint,2.5f); }
  char tb[16]; int el=launch_elapsed_ms(ln,now_ms);
  if(el>0) fmt_time(tb,sizeof tb,el); else snprintf(tb,sizeof tb,"0.00");
  text_c(f,339,248,tb,84,ln.phase==kLaunchRunning?kWhite:kMuted);
  const char*status=
    ln.phase==kLaunchReady?"READY":
    ln.phase==kLaunchRunning?"RUNNING":
    ln.phase==kLaunchDone?(ln.aborted?"ABORTED":"DONE"):
    !ln.last_valid?"NO SPEED DATA":stopped?"PUSH TO ARM":"STOP TO ARM";
  Col sc=ln.phase==kLaunchReady?kAmber:
         ln.phase==kLaunchRunning?kRed:
         ln.phase==kLaunchDone&&!ln.aborted?kIceLite:kMuted;
  pill(f,339,362,status,15,sc,kBorderSoft,2);
  // ARM/RESET button (kLaunchArmBtn geometry shared with touch).
  bool pressed=u.press_x>=0&&rect_hit(kLaunchArmHit,u.press_x,u.press_y);
  bool armable=ln.phase==kLaunchReady||ln.phase==kLaunchRunning||stopped;
  rrect(f,kLaunchArmBtn.x,kLaunchArmBtn.y,kLaunchArmBtn.w,kLaunchArmBtn.h,
        26,pressed?kIceLite:(armable?kIce:kBorder),0.95f);
  rrect(f,kLaunchArmBtn.x+1,kLaunchArmBtn.y+1,kLaunchArmBtn.w-2,
        kLaunchArmBtn.h-2,25,pressed?kRow:kFace,0.94f);
  text_c(f,kLaunchArmBtn.x+kLaunchArmBtn.w/2,kLaunchArmBtn.y+17,
         ln.phase==kLaunchReady||ln.phase==kLaunchRunning?"RESET":"ARM",
         22,armable?kWhite:kFaint,4);
  { char b[48];
    if(L.spd_valid) snprintf(b,sizeof b,"%.0f %s",
      display_speed(s.speed.value,set.units),units_name(set.units));
    else snprintf(b,sizeof b,"-- %s",units_name(set.units));
    pill(f,470,410,b,15,L.spd_valid?kMuted:kAmber,kBorderSoft,1.5f);
    char g[8]; gear_text(g,sizeof g,s.gear);
    char gb[24]; snprintf(gb,sizeof gb,"GEAR %s",L.gear_valid?g:"--");
    pill(f,570,410,gb,15,L.gear_valid?kMuted:kAmber,kBorderSoft,1.5f); }
  // Split rows: label, this run, persisted best, NEW BEST tag.
  for(int i=0;i<kSplitCount;i++){ float y=196+i*62;
    if(i) rect(f,716,(int)y-14,646,1,kBorderSoft,0.8f);
    char lb[24]; snprintf(lb,sizeof lb,"0-%d",kSplitKmh[i]);
    text(f,716,y,lb,28,kMuted,2);
    char vb[16]; fmt_time(vb,sizeof vb,ln.split_ms[i]);
    text_c(f,1010,y-8,vb,54,ln.split_ms[i]?kWhite:kFaint);  // 54 atlas has the dot; 36 does not
    char bb[16]; fmt_time(bb,sizeof bb,set.best_ms[i]);
    text_r(f,1362,y,bb,28,set.best_ms[i]?kIceLite:kFaint,1);
    if(ln.new_best[i]) pill(f,1206,y+14,"NEW BEST",15,kAmber,kAmber,2); }
}

// ---- page WARM-UP: oil/coolant twin dials + trans (MTemps merge) ----
// Dashboard columns like Gauges: Bank 1 / Bank 2 dials side by side,
// never averaged; governing (colder) oil bank vs the OPTIONS target
// drives the READY pill. Car-data temps are a labelled fallback pill
// only -- never copied into a bank dial.
inline void warm_column(FB&f,float x,const char*title,const Channel&c,
                        const Reading&r0,const Reading&r1,uint64_t now_ms){
  card(f,x,104,436,352);
  text_c(f,x+218,128,title,22,kWhite,5);
  Reading d0=r0,d1=r1;  // stale (>8 s) dials gray to --, never freeze
  if(!fresh_slow(r0,now_ms))d0.valid=false;
  if(!fresh_slow(r1,now_ms))d1.valid=false;
  dial(f,x+112,276,kWarmDialRad,c,d0,48);
  dial(f,x+324,276,kWarmDialRad,c,d1,48);
  text_c(f,x+112,392,"BANK 1",15,kFaint,2.5f);
  text_c(f,x+324,392,"BANK 2",15,kFaint,2.5f);
  bool v0=fresh_slow(r0,now_ms), v1=fresh_slow(r1,now_ms);
  char b[32];
  if(v0&&v1) snprintf(b,sizeof b,"Δ %.0f",fabsf(r0.value-r1.value));
  else snprintf(b,sizeof b,"Δ --");
  pill(f,x+218,424,b,15,kMuted,kBorderSoft,1.5f); }
// Single-DME warm-up column: one large dial (trans size), ENGINE
// label, SINGLE DME pill where the twin delta pill sits.
inline void warm_single_column(FB&f,float x,const char*title,
                               const Channel&c,const Reading&r,
                               const Settings&set,uint64_t now_ms){
  card(f,x,104,436,352);
  text_c(f,x+218,128,title,22,kWhite,5);
  Reading d=r; if(!fresh_slow(r,now_ms))d.valid=false;  // stale -> --
  dial(f,x+218,282,kWarmTransRad,c,d,54);
  char b[32];
  snprintf(b,sizeof b,"SINGLE DME%s",
           set.dme_mode==kDmeAuto?" \xC2\xB7 AUTO":"");
  pill(f,x+218,424,b,15,kMuted,kBorderSoft,1.5f); }
inline void page_warm(FB&f,const State&s,const Settings&set,
                      const Live&L,uint64_t now_ms){
  if(L.single){
    warm_single_column(f,38,"OIL TEMP",kChannels[1],
                       s.bank[L.sb].ch[1],set,now_ms);
    warm_single_column(f,502,"COOLANT",kChannels[2],
                       s.bank[L.sb].ch[2],set,now_ms);
  } else {
    warm_column(f,38,"OIL TEMP",kChannels[1],s.bank[0].ch[1],
                s.bank[1].ch[1],now_ms);
    warm_column(f,502,"COOLANT",kChannels[2],s.bank[0].ch[2],
                s.bank[1].ch[2],now_ms); }
  card(f,966,104,436,352);
  text_c(f,1184,128,"TRANS TEMP",22,kWhite,5);
  { Reading td=s.trans; if(!fresh_slow(td,now_ms))td.valid=false;
    dial(f,1184,282,kWarmTransRad,kChannels[3],td,54); }
  text_c(f,1184,412,"GEARBOX",15,kFaint,2.5f);
  // Governing temps: colder bank in twin, the single DME in single.
  bool ov[2]={fresh_slow(s.bank[0].ch[1],now_ms),fresh_slow(s.bank[1].ch[1],now_ms)};
  bool cv[2]={fresh_slow(s.bank[0].ch[2],now_ms),fresh_slow(s.bank[1].ch[2],now_ms)};
  if(L.single){ ov[1-L.sb]=false; cv[1-L.sb]=false; }
  float oil_min=ov[0]&&ov[1]?(s.bank[0].ch[1].value<s.bank[1].ch[1].value
    ?s.bank[0].ch[1].value:s.bank[1].ch[1].value)
    :(ov[0]?s.bank[0].ch[1].value:s.bank[1].ch[1].value);
  float cool_min=cv[0]&&cv[1]?(s.bank[0].ch[2].value<s.bank[1].ch[2].value
    ?s.bank[0].ch[2].value:s.bank[1].ch[2].value)
    :(cv[0]?s.bank[0].ch[2].value:s.bank[1].ch[2].value);
  WarmStatus ws=warm_status(ov[0]||ov[1],oil_min,cv[0]||cv[1],cool_min,
                            set.warm_target);
  char b[64];
  if(ws==kWarmNoData&&(fresh(s.cd_oil,now_ms)||fresh(s.cd_coolant,now_ms))){
    char ob[16],cb[16];
    if(fresh(s.cd_oil,now_ms))snprintf(ob,sizeof ob,"%.0f",s.cd_oil.value);
    else snprintf(ob,sizeof ob,"--");
    if(fresh(s.cd_coolant,now_ms))
      snprintf(cb,sizeof cb,"%.0f",s.cd_coolant.value);
    else snprintf(cb,sizeof cb,"--");
    snprintf(b,sizeof b,"CAR DATA \xC2\xB7 OIL %s \xC2\xB7 COOLANT %s \xC2\xB0""C",ob,cb); }
  else if(ws==kWarmReady)
    snprintf(b,sizeof b,"READY · OIL %.0f / %d °C",oil_min,set.warm_target);
  else if(ws==kWarmWarming)
    snprintf(b,sizeof b,"WARMING · OIL %.0f / %d °C",oil_min,
             set.warm_target);
  else if(ws==kWarmCold)
    snprintf(b,sizeof b,"COLD · OIL %.0f / %d °C",oil_min,set.warm_target);
  else snprintf(b,sizeof b,"NO TEMP DATA");
  Col sc=ws==kWarmReady?kIceLite:ws==kWarmWarming?kAmber:
         ws==kWarmCold?kMuted:kAmber;
  pill(f,720,482,b,15,sc,kBorderSoft,1.5f); }

// Top menu: SHIFT | LAUNCH | WARM-UP segmented tabs centred in the
// header, MDECK wordmark to the left (header), status + EXIT to the
// right. Active tab filled M-Blue, finger-down lights the pressed
// tab. This is the section switch -- not part of the scroll pages.
inline void top_menu(FB&f,const UiState&u){
  int active=section_of_mode(u.set.mode);
  rrect(f,kTopMenuBox.x,kTopMenuBox.y,kTopMenuBox.w,kTopMenuBox.h,20,
        kBorder,0.9f);
  rrect(f,kTopMenuBox.x+1,kTopMenuBox.y+1,kTopMenuBox.w-2,
        kTopMenuBox.h-2,19,kFace,0.94f);
  for(int i=0;i<kSectionCount;i++){
    Rect r=kTopTab[i]; bool on=i==active;
    bool pressed=!u.menu_open&&u.press_x>=0&&
                 rect_hit(top_tab_hit(i),u.press_x,u.press_y);
    if(on){ rrect(f,r.x,r.y,r.w,r.h,18,kIceLite,0.35f);
            rrect(f,r.x+1,r.y+1,r.w-2,r.h-2,17,kIce,0.96f); }
    else if(pressed) rrect(f,r.x,r.y,r.w,r.h,18,kRow,0.9f);
    if(u.top_focus&&i==u.top_sel)
      rrect_stroke(f,r.x-3,r.y-3,r.w+6,r.h+6,20,3,kIceLite,0.98f);
    if(i) rect(f,r.x-4,r.y+8,1,r.h-16,kBorderSoft,0.9f);
    text_c(f,r.x+r.w/2,r.y+9,section_name(i),18,
           on||pressed||(u.top_focus&&i==u.top_sel)?kWhite:kMuted,3); } }

// OPTIONS button, bottom-right on every page (hit area kOptionsHit is
// larger than the drawn pill; finger-down inside it lights the pill).
// MDeck bars 14px tall = 17px wide at +33, word at +62, clear of the O.
inline void options_button(FB&f,const UiState&u){
  bool pressed=!u.menu_open&&u.press_x>=0&&
               rect_hit(kOptionsHit,u.press_x,u.press_y);
  rrect(f,kOptionsBtn.x,kOptionsBtn.y,kOptionsBtn.w,kOptionsBtn.h,21,
        pressed?kIceLite:kBorder,0.95f);
  rrect(f,kOptionsBtn.x+1,kOptionsBtn.y+1,kOptionsBtn.w-2,kOptionsBtn.h-2,
        20,pressed?kRow:kFace,0.94f);
  mdeck_mark(f,kOptionsBtn.x+33,kOptionsBtn.y+14,14);
  text(f,kOptionsBtn.x+62,kOptionsBtn.y+13,"OPTIONS",15,
       pressed?kWhite:kMuted,2); }

// Visible X EXIT button in the header, pinned at kExitBtn (the status
// pill ends to its left, so SIM/LIVE/CAR DATA width never shifts it).
// Drawn last, over the menu dim too: it exits from anywhere, and the
// finger-down state lights it like OPTIONS.
inline void exit_button(FB&f,const UiState&u){
  bool pressed=u.press_x>=0&&rect_hit(kExitHit,u.press_x,u.press_y);
  rrect(f,kExitBtn.x,kExitBtn.y,kExitBtn.w,kExitBtn.h,15,
        pressed?kRed:kBorder,pressed?0.95f:0.9f);
  rrect(f,kExitBtn.x+1,kExitBtn.y+1,kExitBtn.w-2,kExitBtn.h-2,14,
        pressed?kRow:kFace,0.94f);
  float cx=kExitBtn.x+29, cy=kExitBtn.y+kExitBtn.h/2;
  line(f,cx-6,cy-6,cx+6,cy+6,2.4f,kRed);
  line(f,cx-6,cy+6,cx+6,cy-6,2.4f,kRed);
  text(f,kExitBtn.x+44,kExitBtn.y+8,"EXIT",15,
       pressed?kWhite:kMuted,2); }

// Settings-saved toast, bottom-centre: below the menu panel (ends
// y=464) and clear of the page dots, OPTIONS and the side pills, so
// it confirms a change/close without covering any control. Fades out
// over its last 400 ms.
inline void saved_toast(FB&f,const UiState&u,uint64_t now_ms){
  if(!ui_toast_visible(u,now_ms)) return;
  bool ok=u.toast_kind==kToastSaved;
  const char*msg=ok?"SETTINGS SAVED":"SETTINGS NOT SAVED";
  float remain=(float)(u.toast_until_ms-now_ms);
  float a=remain<400?remain/400.0f:1;
  float w=text_w(msg,15,2)+64, h=34, x=720-w/2, y=494-h/2;
  Col accent=ok?kIceLite:kAmber;
  rrect(f,x,y,w,h,h/2,accent,0.85f*a);
  rrect(f,x+1,y+1,w-2,h-2,h/2-1,kFace,0.96f*a);
  float mx=x+24, cy=494;
  if(ok){ line(f,mx-7,cy,mx-2,cy+5,2.4f,accent,a);
          line(f,mx-2,cy+5,mx+8,cy-6,2.4f,accent,a); }
  else { line(f,mx-6,cy-6,mx+6,cy+6,2.4f,accent,a);
         line(f,mx-6,cy+6,mx+6,cy-6,2.4f,accent,a); }
  text_c(f,720+12,494-6,msg,15,ok?kWhite:kAmber,2,a); }

// Options menu overlay: dim page, charcoal card, wheel/push/back hints.
inline void render_menu(FB&f,const UiState&u){
  rect(f,0,0,FB::W,FB::H,kBlack,0.62f);
  card(f,kMenuPanel.x,kMenuPanel.y,kMenuPanel.w,kMenuPanel.h,kBorder,1);
  // MDeck bars 25px tall = 30px wide at +28; title starts at +74 so
  // the mark never covers the O.
  mdeck_mark(f,kMenuPanel.x+28,kMenuPanel.y+22,25);
  text(f,kMenuPanel.x+74,kMenuPanel.y+21,"OPTIONS",28,kWhite,4);
  text_r(f,kMenuPanel.x+kMenuPanel.w-28,kMenuPanel.y+27,
         mode_name(u.set.mode),15,kFaint,2.5f);
  rect(f,kMenuPanel.x+28,kMenuPanel.y+62,kMenuPanel.w-56,1,kBorderSoft,0.9f);
  static const char*labels[kMenuRows]=
    {"SPEED UNITS","SHIFT POINT","SHIFT PAGE","WARM-UP TARGET",
     "DME MODE","DONE"};
  for(int i=0;i<kMenuRows;i++){
    Rect r=menu_row_rect(i); bool sel=i==u.sel;
    bool pressed=u.press_x>=0&&rect_hit(menu_row_hit(i),u.press_x,u.press_y);
    if(pressed&&!sel) rrect(f,r.x,r.y,r.w,r.h,12,kRow,0.85f);
    if(sel){ rrect(f,r.x,r.y,r.w,r.h,12,u.editing?kIce:kBorder,0.95f);
      rrect(f,r.x+1,r.y+1,r.w-2,r.h-2,11,kRow,0.96f);
      rect(f,r.x,r.y+10,3,r.h-20,kIceLite,0.95f); }
    text(f,r.x+22,r.y+15,labels[i],18,sel?kWhite:kMuted,2.5f);
    char v[32];
    if(i==0) snprintf(v,sizeof v,"%s",units_name(u.set.units));
    else if(i==1) snprintf(v,sizeof v,"%d rpm",u.set.shift_rpm);
    else if(i==2) snprintf(v,sizeof v,"%s",mode_name(u.set.shift_page));
    else if(i==3) snprintf(v,sizeof v,"%d °C",u.set.warm_target);
    else if(i==4) snprintf(v,sizeof v,"%s",dme_mode_name(u.set.dme_mode));
    else snprintf(v,sizeof v,"CLOSE");
    Col vc=sel?(u.editing?kIceLite:kWhite):kFaint;
    if(sel&&i<kMenuRows-1){  // chevrons drawn (no < > in font atlas)
      float vw=text_w(v,22,1), cy=r.y+r.h/2;
      text_r(f,r.x+r.w-48,r.y+13,v,22,vc,1);
      float lx=r.x+r.w-48-vw-26, rx=r.x+r.w-34;
      line(f,lx+9,cy-8,lx,cy,2.4f,kIceLite); line(f,lx,cy,lx+9,cy+8,2.4f,kIceLite);
      line(f,rx,cy-8,rx+9,cy,2.4f,kIceLite); line(f,rx+9,cy,rx,cy+8,2.4f,kIceLite); }
    else text_r(f,r.x+r.w-22,r.y+13,v,22,vc,1); }
  text_c(f,720,kMenuPanel.y+kMenuPanel.h-30,
         u.editing?"WHEEL CHANGE · PUSH DONE · BACK CLOSE"
                  :"WHEEL/SWIPE SCROLL · TAP LEFT/RIGHT · BACK",
         15,kFaint,2.2f); }

inline void render_shift(FB&f,const State&s,uint64_t now_ms,
                         const UiState&u,const State*raw=NULL){
  header(f,"",s,kExitBtn.x-12);  // MDECK wordmark; tabs name the section
  top_menu(f,u);
  Live L=live_of(s,u.set,now_ms);
  if(raw){  // lamps/flash from RAW rpm: immediate at the shift point,
            // even while the blue arc is still easing up to it
    float rh=0; bool cd=false;
    if(effective_rpm_fast(*raw,now_ms,&rh,&cd,L.single?L.sb:-1)){
      L.hi_raw=rh;
      L.flash=shift_flash(rh,rh,(float)u.set.shift_rpm,now_ms); } }
  shift_strip(f,L.hi_raw,L.rpm_valid,u.set.shift_rpm,L.flash);
  if(u.set.mode==kPageGear) page_gear(f,s,u.set,L,now_ms);
  else if(u.set.mode==kPageRpm) page_rpm(f,s,u.set,L,now_ms);
  else if(u.set.mode==kPageLaunch) page_launch(f,s,u.set,L,now_ms,u);
  else if(u.set.mode==kPageWarm) page_warm(f,s,u.set,L,now_ms);
  else page_full(f,s,u.set,L,now_ms);
  if(L.flash){  // dramatic but clean: crimson frame + glow
    rrect_stroke(f,2,2,FB::W-4,FB::H-4,26,3,kRed,0.30f);
    rrect_stroke(f,6,6,FB::W-12,FB::H-12,24,4,kRed,0.95f); }
  // Footer dots are SHIFT sub-pages only; LAUNCH/WARM-UP are top-menu
  // sections, not scroll pages, so they get a tilt hint instead.
  if(u.top_focus)
    text_c(f,720,515,"ROTATE SELECT  PUSH GO  TILT DOWN BACK",
           15,kIceLite,2.5f);
  else {
    if(u.set.mode<kShiftPageCount) footer(f,u.set.mode,kShiftPageCount);
    text_c(f,FB::W/2,515,"TILT UP: TOP MENU",15,kFaint,2.5f); }
  options_button(f,u);
  if(u.menu_open) render_menu(f,u);
  exit_button(f,u);        // over the menu dim: always visible
  saved_toast(f,u,now_ms); }
inline void render_shift(FB&f,const State&s,uint64_t now_ms){
  UiState u; render_shift(f,s,now_ms,u); }
#ifdef MDECK_SIM
inline State sim_shift(){ State s; s.sim=true;
  s.dme_presence[0]=s.dme_presence[1]=kDmePresent;
  s.bank[0].rpm.valid=true; s.bank[0].rpm.value=6600;
  s.bank[1].rpm.valid=true; s.bank[1].rpm.value=6560;
  s.speed.valid=true; s.speed.value=104;  // km/h layout
  s.gear.valid=true; s.gear.gear=3; s.gear.raw_code=7;
  s.cd_rpm.valid=true; s.cd_rpm.value=6600;
  s.cd_coolant.valid=true; s.cd_coolant.value=96;
  s.cd_oil.valid=true; s.cd_oil.value=104;
  // Warm-up temps (twin banks separate, trans single).
  s.bank[0].ch[1].valid=true; s.bank[0].ch[1].value=104;
  s.bank[1].ch[1].valid=true; s.bank[1].ch[1].value=107;
  s.bank[0].ch[2].valid=true; s.bank[0].ch[2].value=96;
  s.bank[1].ch[2].valid=true; s.bank[1].ch[2].value=97;
  s.trans.valid=true; s.trans.value=88; return s; }
#endif  // MDECK_SIM: mock data is desktop-only, never in the car binary
} // namespace mdeck
