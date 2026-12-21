#include "../src/app_render.hpp"
#include <stdio.h>
#include <string.h>
using namespace mdeck; static int fails=0,total=0;
#define CK(x) do{total++; if(!(x)){fails++; printf("FAIL %d %s\n",__LINE__,#x);}}while(0)
static bool near(float a,float b){ return fabsf(a-b)<0.02f; }
int main(){
  {
    AlternatingReply prior;
    DmeDetector det;
    CK(!prior.paired(1,0));
    for(int i=0;i<kDmeAbsentMisses;++i){
      uint64_t t=100+10000*i;
      det.feed(0,1,false);
      prior.finish(0,1,t);
      CK(!prior.paired(0,t)&&prior.paired(1,t+1000));
      CK(!prior.paired(1,t+1501)&&!prior.paired(1,t-1));
      det.feed(1,-1,prior.paired(1,t+1000));
      prior.finish(1,-1,t+1000);
      CK(!prior.paired(0,t+1001));
    }
    CK(det.presence[1]==kDmeAbsent);
    CK(det.feed(1,1,false)&&det.presence[1]==kDmePresent);
    prior.finish(0,1,50000);
    prior.finish(1,0,50100);
    CK(!prior.paired(1,50200)&&!prior.paired(0,50200));
  }
  RetryDelay delays[2];
  delays[0].result(-1,100); delays[0].result(0,200);
  CK(delays[0].ready(200));
  delays[0].result(-1,300);
  CK(!delays[0].ready(2299)&&delays[1].ready(301));
  CK(delays[0].ready(2300));
  for(unsigned i=1;i<=12;++i) delays[0].result(-1,i*20000);
  CK(!delays[0].ready(255999)&&delays[0].ready(256000));
  delays[0].result(1,256000);
  CK(delays[0].misses==0&&delays[0].ready(256000));
  uint8_t boost[]={0x64,0x00}, baro[]={0x58,0x00};
  Reading r=dec_boost_psi(boost,2,baro,2,1); CK(r.valid&&near(r.value,112*0.1450377f));
  uint8_t sent[]={0xFF,0xFF}; CK(!dec_boost_psi(sent,2,baro,2,1).valid);
  CK(!dec_boost_psi(boost,1,baro,2,1).valid); CK(!dec_boost_psi(boost,2,baro,0,1).valid);
  uint8_t ot[]={164}; CK(near(dec_oil_temp(ot,1,1).value,104));
  uint8_t otf[]={0xFF}; CK(!dec_oil_temp(otf,1,1).valid);
  uint8_t cool[]={0x0E,0x6A}; CK(near(dec_coolant(cool,2,1).value,95.86f));
  CK(!dec_coolant(cool,1,1).valid);
  uint8_t tr[]={128}; CK(near(dec_trans_temp(tr,1,1).value,88));
  uint8_t ia[]={115}; CK(near(dec_intake(ia,1,1).value,38.25f));
  uint8_t op[]={0x11,0xF8}; CK(near(dec_oil_press(op,2,1).value,4.6f));
  uint8_t opf[]={0xFF,0xFF}; CK(!dec_oil_press(opf,2,1).valid);
  uint8_t rail[]={0x29,0x04}; CK(near(dec_rail(rail,2,1).value,210));
  uint8_t tim[]={0x00,0x7D}; CK(near(dec_timing(tim,2,1).value,12.5f));
  uint8_t timn[]={0xFF,0x9C}; CK(near(dec_timing(timn,2,1).value,-10.0f));
  uint8_t lam[]={0x0D,0xC0}; CK(near(dec_lambda(lam,2,1).value,0.859f));
  uint8_t blk[32]={0}; blk[6]=0x19; blk[7]=0x10;
  CK(near(dec_rpm_4000(blk,32,1).value,3208));  // raw 6416 = 3208 rpm (u16/2)
  CK(!dec_rpm_4000(blk,16,1).valid);
  blk[6]=0x05; blk[7]=0x61;  // raw 1377: Moe idle 2026-12-17
  CK(near(dec_rpm_4000(blk,32,1).value,688.5f));
  blk[6]=0x38; blk[7]=0x40;  // raw 14400 = 7200 rpm, must stay valid
  CK(near(dec_rpm_4000(blk,32,1).value,7200));
  CK(bank_ecu(0)==0x12&&bank_ecu(1)==0x13);
  State s=sim_shift(); CK(s.bank[0].ch[0].value!=s.bank[1].ch[0].value || s.bank[0].rpm.value!=s.bank[1].rpm.value);
  Reading hot; hot.valid=true; hot.value=150; CK(zone_of(kChannels[1],hot)==kDanger);
  Reading inv; CK(zone_of(kChannels[1],inv)==kInvalid);
  CK(shift_lamps(4000,6800,12)==0); CK(shift_lamps(6800,6800,12)==12);
  CK(shift_lamps(5550,6800,12)>=5&&shift_lamps(5550,6800,12)<=7);
  CK(shift_flash(6900,1000,6800,0)); CK(!shift_flash(6000,6100,6800,0));

  // Car data (nf-gauges route): parse, sentinel filtering, gear codes.
  CK(near(dec_cd_rpm("{\"RPMSpeed\":812}",1).value,812));
  CK(!dec_cd_rpm("{\"RPMSpeed\":65535}",1).valid);  // unavailable
  CK(!dec_cd_rpm("{\"RPMSpeed\":12001}",1).valid);
  CK(dec_cd_rpm("{\"RPMSpeed\":0}",1).valid);
  CK(!dec_cd_rpm("{\"RPM\":812}",1).valid);  // exact key only
  CK(!dec_cd_rpm("not json",1).valid); CK(!dec_cd_rpm(NULL,1).valid);
  CK(near(dec_cd_speed("{\"speedActual\":104}",1).value,104));
  CK(dec_cd_speed("{\"speedActual\":0}",1).valid);
  CK(!dec_cd_speed("{\"speedActual\":65535}",1).valid);
  CK(!dec_cd_speed("{\"speedActual\":401}",1).valid);
  CK(near(dec_cd_temp("{\"temperature\":{\"engine\":92,\"oil\":104}}","engine",1).value,92));
  CK(near(dec_cd_temp("{\"temperature\":{\"engine\":92,\"oil\":104}}","oil",1).value,104));
  CK(!dec_cd_temp("{\"temperature\":{\"engine\":255,\"oil\":255}}","engine",1).valid);
  CK(!dec_cd_temp("{\"temperature\":{\"engine\":255,\"oil\":255}}","oil",1).valid);
  { char g[8]; Gear gr;
    gr=dec_cd_gear("{\"gear\":1}",1); gear_text(g,sizeof g,gr); CK(gr.valid&&!strcmp(g,"N"));
    gr=dec_cd_gear("{\"gear\":2}",1); gear_text(g,sizeof g,gr); CK(gr.valid&&!strcmp(g,"R"));
    gr=dec_cd_gear("{\"gear\":3}",1); gear_text(g,sizeof g,gr); CK(gr.valid&&!strcmp(g,"P"));
    gr=dec_cd_gear("{\"gear\":5}",1); gear_text(g,sizeof g,gr); CK(gr.valid&&!strcmp(g,"1"));
    gr=dec_cd_gear("{\"gear\":12}",1); gear_text(g,sizeof g,gr); CK(gr.valid&&!strcmp(g,"8"));
    CK(!dec_cd_gear("{\"gear\":0}",1).valid);
    CK(!dec_cd_gear("{\"gear\":4}",1).valid);
    CK(!dec_cd_gear("{\"gear\":13}",1).valid);
    CK(!dec_cd_gear("{}",1).valid); }
  { int m=-1; CK(dec_cd_mode("{\"mode\":5}",&m)&&m==5);
    CK(!dec_cd_mode("{\"mode\":65535}",&m)); CK(!dec_cd_mode("{}", &m)); }
  // Effective RPM: twin-DME diag primary, car-data fallback only.
  { State st; float out=0; bool cd=true;
    CK(!effective_rpm(st,1000,&out,&cd));
    st.cd_rpm.valid=true; st.cd_rpm.value=812; st.cd_rpm.at_ms=1000;
    CK(effective_rpm(st,1000,&out,&cd)&&cd&&near(out,812));
    st.bank[0].rpm.valid=true; st.bank[0].rpm.value=900; st.bank[0].rpm.at_ms=1000;
    st.bank[1].rpm.valid=true; st.bank[1].rpm.value=950; st.bank[1].rpm.at_ms=1000;
    CK(effective_rpm(st,1000,&out,&cd)&&!cd&&near(out,950));  // higher bank
    st.bank[0].rpm.at_ms=1000; st.bank[1].rpm.at_ms=1000; st.cd_rpm.at_ms=9000;
    CK(effective_rpm(st,9000,&out,&cd)&&cd&&near(out,812));  // diag stale
    CK(!effective_rpm(st,20000,&out,&cd)); }  // both stale -> --

  // Editable settings: defaults, clamp, persist format round-trip.
  { Settings d; CK(d.units==kKmh&&d.shift_rpm==6800&&d.mode==kPageFull);
    char buf[128]; serialize_settings(d,buf,sizeof buf);
    Settings r=parse_settings(buf);
    CK(r.units==kKmh&&r.shift_rpm==6800&&r.mode==kPageFull);
    Settings m; m.units=kMph; m.shift_rpm=6500; m.mode=kPageGear;
    serialize_settings(m,buf,sizeof buf);
    r=parse_settings(buf);
    CK(r.units==kMph&&r.shift_rpm==6500&&r.mode==kPageGear);
    r=parse_settings("units=mph\nshift_rpm=99999\nmode=rpm\njunk=1\n");
    CK(r.units==kMph&&r.shift_rpm==kShiftRpmMax&&r.mode==kPageRpm);
    r=parse_settings("shift_rpm=1234\n"); CK(r.shift_rpm==kShiftRpmMin);
    r=parse_settings("shift_rpm=6749\n"); CK(r.shift_rpm==6700);  // snapped
    r=parse_settings("garbage\nunits=parsecs\nmode=sideways\n");
    CK(r.units==kKmh&&r.shift_rpm==6800&&r.mode==kPageFull);
    r=parse_settings(NULL); CK(r.shift_rpm==6800);
    r=parse_settings("units=mph\r\nshift_rpm=6500\r\nmode=gear\r\n");
    CK(r.units==kMph&&r.shift_rpm==6500&&r.mode==kPageGear);  // CRLF
    r=parse_settings(""); CK(r.units==kKmh&&r.mode==kPageFull); }
  // Speed conversion (raw assumed km/h) + arc scales.
  CK(near(display_speed(100,kKmh),100));
  CK(near(display_speed(100,kMph),62.1371f));
  CK(near(display_speed(0,kMph),0));
  CK(speed_scale_max(kKmh)==200&&speed_scale_max(kMph)==160);
  // Options menu state machine: push opens, wheel scrolls, push edits,
  // wheel changes value, back closes menu before it exits the app.
  { UiState u; CK(!u.menu_open&&u.sel==0);
    CK(ui_back(u)==kUiExitApp);                 // back on main exits
    ui_push(u); CK(u.menu_open&&!u.editing&&u.sel==0);
    CK(!ui_wheel(u,1)&&u.sel==1);               // scroll, no change
    CK(!ui_wheel(u,-1)&&u.sel==0);
    CK(!ui_wheel(u,-1)&&u.sel==kMenuRows-1);    // wraps to Done
    CK(ui_push(u)==kUiCloseMenu&&!u.menu_open); // Done closes
    ui_option_key(u); CK(u.menu_open&&u.sel==0);
    ui_wheel(u,1); CK(u.sel==1);                // shift point row
    CK(ui_push(u)==kUiNone&&u.editing);
    CK(ui_wheel(u,1)&&u.set.shift_rpm==6900);   // +100 per detent
    CK(ui_wheel(u,-3)&&u.set.shift_rpm==6600);
    CK(ui_push(u)==kUiChanged&&!u.editing);     // confirm edit
    CK(ui_back(u)==kUiCloseMenu&&!u.menu_open); // back closes menu
    CK(u.set.shift_rpm==6600);                  // value kept
    CK(ui_back(u)==kUiExitApp); }               // back again exits
  { UiState u; ui_push(u);                      // units row editing
    ui_push(u); CK(u.editing);
    CK(ui_wheel(u,1)&&u.set.units==kMph);
    CK(ui_back(u)==kUiChanged&&!u.editing&&u.menu_open);  // back ends edit
    CK(u.set.units==kMph);
    ui_wheel(u,2); CK(u.sel==2);                // page row
    CK(ui_tilt(u,1)&&u.set.mode==kPageGear);    // tilt adjusts directly
    CK(ui_tilt(u,-1)&&u.set.mode==kPageFull);
    ui_option_key(u); CK(!u.menu_open); }       // OPTION toggles closed
  { UiState u;  // wheel cycles SHIFT sub-pages only, never top menu
    CK(ui_wheel(u,1)&&u.set.mode==kPageGear);
    CK(ui_wheel(u,1)&&u.set.mode==kPageRpm);
    CK(ui_wheel(u,1)&&u.set.mode==kPageFull);   // wraps inside SHIFT
    CK(ui_wheel(u,-1)&&u.set.mode==kPageRpm);
    CK(!ui_wheel(u,0));
    CK(ui_set_section(u,kSectionLaunch)&&u.set.mode==kPageLaunch);
    CK(!ui_wheel(u,1)&&u.set.mode==kPageLaunch);  // no scroll-switch
    CK(!ui_wheel(u,-1)&&u.set.mode==kPageLaunch);
    CK(ui_set_section(u,kSectionWarmUp)&&u.set.mode==kPageWarm);
    CK(!ui_wheel(u,3)&&u.set.mode==kPageWarm);
    CK(ui_set_section(u,kSectionShift)&&u.set.mode==kPageRpm);
    // ^ SHIFT tab restores the last SHIFT sub-page (RPM), not FULL
    CK(!ui_set_section(u,kSectionShift));       // already there
    CK(!ui_set_section(u,3)&&!ui_set_section(u,-1)); }
  { UiState u;  // tilt switches top menu, clamped at both ends
    CK(!ui_tilt(u,-1)&&u.set.mode==kPageFull);  // already SHIFT
    CK(ui_tilt(u,1)&&u.set.mode==kPageLaunch);
    CK(ui_tilt(u,1)&&u.set.mode==kPageWarm);
    CK(!ui_tilt(u,1)&&u.set.mode==kPageWarm);   // clamped, no wrap
    CK(ui_tilt(u,-1)&&u.set.mode==kPageLaunch);
    CK(ui_tilt(u,-1)&&u.set.mode==kPageFull); }
  { UiState u;  // top-tab taps switch section, geometry in header band
    CK(top_tab_at(kTopTab[0].x+10,25)==kSectionShift);
    CK(top_tab_at(kTopTab[1].x+110,25)==kSectionLaunch);
    CK(top_tab_at(kTopTab[2].x+210,51)==kSectionWarmUp);
    CK(top_tab_at(200,25)==-1);                 // logo side: no tab
    CK(top_tab_at(720,80)==-1);                 // below header: no tab
    CK(kTopTab[2].x+kTopTab[2].w<1139);         // clear of status pill
    CK(ui_touch_main(u,kTopTab[1].x+110,25)&&u.set.mode==kPageLaunch);
    CK(!ui_touch_main(u,kTopTab[1].x+110,25));  // same tab: no change
    CK(ui_touch_main(u,kTopTab[2].x+110,25)&&u.set.mode==kPageWarm);
    CK(!ui_touch_main(u,720,300)&&u.set.mode==kPageWarm);
    // ^ WARM-UP body tap never page-switches
    CK(ui_touch_main(u,kTopTab[0].x+110,25)&&u.set.mode==kPageFull); }
  { Settings s; s.mode=kPageWarm; s.shift_page=kPageGear;
    char buf[256]; serialize_settings(s,buf,sizeof buf);
    Settings r=parse_settings(buf);
    CK(r.mode==kPageWarm&&r.shift_page==kPageGear);
    r=parse_settings("mode=gear\n");            // old file, no shift_page
    CK(r.mode==kPageGear&&r.shift_page==kPageGear);
    r=parse_settings("mode=launch\nshift_page=rpm\n");
    CK(r.mode==kPageLaunch&&r.shift_page==kPageRpm); }
  { UiState u; u.set.shift_rpm=kShiftRpmMax;    // clamp, never wraps
    adjust_setting(u.set,1,1); CK(u.set.shift_rpm==kShiftRpmMax);
    u.set.shift_rpm=kShiftRpmMin;
    adjust_setting(u.set,1,-1); CK(u.set.shift_rpm==kShiftRpmMin); }
  // Units are set by direction, never toggled by parity: a 2-detent
  // wheel event while editing cannot land back where it started, and
  // spinning against a clamp reports no change (no settings rewrite).
  { UiState u; ui_push(u); ui_push(u); CK(u.editing&&u.sel==0);
    CK(ui_wheel(u,2)&&u.set.units==kMph);
    CK(!ui_wheel(u,1)&&u.set.units==kMph);
    CK(ui_wheel(u,-1)&&u.set.units==kKmh);
    CK(!ui_wheel(u,-3)&&u.set.units==kKmh);
    u.sel=1; u.set.shift_rpm=kShiftRpmMax;
    CK(!ui_wheel(u,3)&&u.set.shift_rpm==kShiftRpmMax); }
  // Touch taps: OPTIONS hit area opens, left edge = previous page,
  // elsewhere = next. Menu row left half steps back, right half steps
  // forward (touch can lower the shift point); Done/outside closes.
  { UiState u;
    CK(!ui_touch_main(u,kOptionsHit.x+10,kOptionsHit.y+10)&&u.menu_open);
    Rect r0=menu_row_rect(0);
    CK(!ui_touch_menu(u,r0.x+20,r0.y+20)&&u.set.units==kKmh);  // left=-1
    CK(ui_touch_menu(u,r0.x+r0.w-20,r0.y+20)&&u.set.units==kMph);
    Rect r1=menu_row_rect(1);
    CK(ui_touch_menu(u,r1.x+r1.w-20,r1.y+20)&&u.sel==1&&
       u.set.shift_rpm==6900);
    CK(ui_touch_menu(u,r1.x+20,r1.y+20)&&u.set.shift_rpm==6800);  // down
    Rect rd=menu_row_rect(kMenuRows-1);
    CK(!ui_touch_menu(u,rd.x+20,rd.y+20)&&!u.menu_open);
    CK(ui_touch_main(u,720,300)&&u.set.mode==kPageGear);   // tap = next
    CK(ui_touch_main(u,100,300)&&u.set.mode==kPageFull);   // left = prev
    ui_push(u); CK(u.menu_open);
    CK(!ui_touch_menu(u,60,300)&&!u.menu_open); }  // outside panel closes
  // Visible EXIT button geometry: pinned to the header right margin
  // (ends x=1402 whatever the status pill says), hit area is the
  // button padded inside the header band. Main checks kExitHit before
  // menu/main dispatch, so it exits with the menu open too.
  CK(kExitBtn.x+kExitBtn.w==1402&&kExitBtn.y==10);
  CK(rect_hit(kExitHit,kExitBtn.x,kExitBtn.y));
  CK(rect_hit(kExitHit,kExitBtn.x+kExitBtn.w-1,kExitBtn.y+kExitBtn.h-1));
  CK(rect_hit(kExitHit,kExitBtn.x+kExitBtn.w/2,kExitBtn.y+kExitBtn.h/2));
  CK(!rect_hit(kExitHit,kExitHit.x-1,25));       // status-pill side
  CK(!rect_hit(kExitHit,1400,kExitHit.y+kExitHit.h));  // below header
  CK(!rect_hit(kExitHit,1439,0));                // old invisible corner
  // OPTIONS pill fits logo + word: 14px logo is 39px wide at +26,
  // word starts +76 (11px clear of the logo, O never covered).
  CK(kOptionsBtn.x+kOptionsBtn.w==1402);
  CK(26+14*224/80<76);
  CK(rect_hit(kOptionsHit,kOptionsBtn.x,kOptionsBtn.y));
  CK(rect_hit(kOptionsHit,kOptionsBtn.x+kOptionsBtn.w-1,
              kOptionsBtn.y+kOptionsBtn.h-1));
  // Saved toast: visible from the mark until its deadline, then gone;
  // not-saved is a distinct kind so a failed write never claims saved.
  { UiState u; CK(!ui_toast_visible(u,0));
    ui_show_toast(u,kToastSaved,1000);
    CK(u.toast_kind==kToastSaved&&ui_toast_visible(u,1000));
    CK(ui_toast_visible(u,3199)&&!ui_toast_visible(u,3200));
    ui_show_toast(u,kToastNotSaved,5000);
    CK(u.toast_kind==kToastNotSaved&&ui_toast_visible(u,5000)); }
  // Gesture classifier: tap commits on Up only, swipe needs a dominant
  // axis, short/diagonal drags and Cancel fire nothing.
  { TouchTracker t; Gesture g;
    g=t.feed(kTouchDown,720,300); CK(g.kind==kGestureNone);
    g=t.feed(kTouchMove,724,302); CK(g.kind==kGestureNone);
    g=t.feed(kTouchUp,724,302);
    CK(g.kind==kGestureTap&&g.x==720&&g.y==300);
    g=t.feed(kTouchUp,724,302); CK(g.kind==kGestureNone);  // no press
    t.feed(kTouchDown,900,300); g=t.feed(kTouchUp,700,310);
    CK(g.kind==kGestureSwipe&&g.dx==-200);
    t.feed(kTouchDown,720,300); g=t.feed(kTouchUp,760,300);
    CK(g.kind==kGestureNone);                               // dead zone
    t.feed(kTouchDown,720,300); g=t.feed(kTouchUp,800,380);
    CK(g.kind==kGestureNone);                               // diagonal
    t.feed(kTouchDown,720,300); t.feed(kTouchCancel,720,300);
    g=t.feed(kTouchUp,720,300); CK(g.kind==kGestureNone); } // cancelled
  // Swipes: pages on main, selection/value in the menu.
  { UiState u;
    CK(ui_swipe_main(u,-200,0)&&u.set.mode==kPageGear);  // left = next
    CK(ui_swipe_main(u,200,0)&&u.set.mode==kPageFull);   // right = prev
    CK(ui_swipe_main(u,0,-200)&&u.set.mode==kPageGear);  // up = next
    CK(ui_swipe_main(u,0,200)&&u.set.mode==kPageFull); } // down = prev
  { UiState u; ui_push(u); CK(u.menu_open&&u.sel==0);
    CK(!ui_swipe_menu(u,720,400,0,-60)&&u.sel==1);   // up scrolls down
    CK(!ui_swipe_menu(u,720,250,0,60)&&u.sel==0);    // down scrolls back
    CK(!ui_swipe_menu(u,720,250,0,-400)&&u.sel==kMenuRows-1);  // clamps
    Rect r1=menu_row_rect(1);
    CK(ui_swipe_menu(u,r1.x+100,r1.y+25,80,0)&&u.sel==1&&
       u.set.shift_rpm==6900);                       // right steps up
    CK(ui_swipe_menu(u,r1.x+300,r1.y+25,-80,0)&&u.set.shift_rpm==6800);
    u.set.shift_rpm=kShiftRpmMax;
    CK(!ui_swipe_menu(u,r1.x+100,r1.y+25,80,0)); }  // clamp: no change
  // Live-settings mirror: declared choices apply, unknown/invalid are
  // ignored (never reset to default), OPTIONS-only shift values (6900)
  // are not live values. Precedence truth table + status line <=24.
  { Settings s;  // defaults kmh/6800/full
    CK(apply_live_setting(s,"units","mph")&&s.units==kMph);
    CK(!apply_live_setting(s,"units","mph"));            // no change
    CK(!apply_live_setting(s,"units","parsecs")&&s.units==kMph);
    CK(apply_live_setting(s,"shift_rpm","7200")&&s.shift_rpm==7200);
    CK(!apply_live_setting(s,"shift_rpm","6900")&&s.shift_rpm==7200);
    CK(!apply_live_setting(s,"shift_rpm","99999")&&s.shift_rpm==7200);
    CK(apply_live_setting(s,"mode","gear")&&s.mode==kPageGear);
    CK(!apply_live_setting(s,"mode","sideways")&&s.mode==kPageGear);
    CK(!apply_live_setting(s,"debug_log","on"));         // main handles
    CK(!apply_live_setting(s,"nope","x"));
    CK(!apply_live_setting(s,NULL,"mph"));
    CK(!apply_live_setting(s,"units",NULL)); }
  CK(live_should_apply(false,false,false,true));    // changed while running
  CK(live_should_apply(false,true,false,true));     // running: changed key applies
  CK(!live_should_apply(false,true,true,true));     // running: unchanged key must not clobber OPTIONS
  CK(live_should_apply(true,true,false,true));      // phone edit while closed
  CK(!live_should_apply(true,true,true,true));      // unchanged: OPTIONS win
  CK(!live_should_apply(true,false,false,true));    // first record: OPTIONS win
  CK(live_should_apply(true,false,false,false));    // fresh: live is initial
  { char st[32];
    format_status(st,sizeof st,true,6120.4f,"3",6800);
    CK(!strcmp(st,"6120 rpm G3")&&strlen(st)<=24);
    format_status(st,sizeof st,true,6900,"3",6800);
    CK(!strcmp(st,"SHIFT 6900 G3")&&strlen(st)<=24);
    format_status(st,sizeof st,false,0,"--",6800);
    CK(!strcmp(st,"-- rpm --"));
    format_status(st,sizeof st,true,812,"P",6800);
    CK(!strcmp(st,"812 rpm GP")); }
  // Launch sprint timer: arm only stopped, interpolated splits,
  // persisted bests, abort/reset. Synthetic profile, exact crossings:
  // start back-interpolated to 0 between (1000,0)-(1400,18) = 1000;
  // 60 crossed between (1900,42)-(2400,68): 1900+18/26*500 = 2246.
  { Settings set; LaunchState L;
    CK(!launch_toggle(L));                       // no speed data yet
    launch_feed(L,set,true,40,500);
    CK(!launch_toggle(L));                       // moving: cannot arm
    launch_feed(L,set,true,0,1000);
    CK(launch_toggle(L)&&L.phase==kLaunchReady);
    launch_feed(L,set,true,18,1400);             // crosses 5: running
    CK(L.phase==kLaunchRunning&&L.start_ms==1000);
    launch_feed(L,set,true,42,1900);
    launch_feed(L,set,true,68,2400);
    CK(L.split_ms[0]==1246);                     // 2246-1000
    CK(set.best_ms[0]==1246&&L.new_best[0]);
    launch_feed(L,set,true,97,3100);
    launch_feed(L,set,true,104,3300);
    CK(L.split_ms[1]>2000&&L.split_ms[1]<2400);
    CK(launch_toggle(L)&&L.phase==kLaunchIdle);  // reset mid-run
    CK(set.best_ms[0]==1246);                    // record kept
    // Slower rerun does not replace the best.
    launch_feed(L,set,true,0,10000); CK(launch_toggle(L));
    launch_feed(L,set,true,20,11000);
    launch_feed(L,set,true,65,13000);
    CK(L.split_ms[0]>1246&&set.best_ms[0]==1246&&!L.new_best[0]);
    // Lifting off and stopping before 0-100 aborts, splits kept.
    launch_feed(L,set,true,0,15000);
    CK(L.phase==kLaunchDone&&L.aborted&&L.split_ms[0]>0);
    CK(launch_elapsed_ms(L,99999)==L.split_ms[0]);
    // Invalid speed mid-run aborts (never freezes a fake time).
    launch_feed(L,set,true,0,20000); CK(launch_toggle(L));
    launch_feed(L,set,true,30,20500);
    CK(L.phase==kLaunchRunning);
    launch_feed(L,set,false,0,21000);
    CK(L.phase==kLaunchDone&&L.aborted); }
  // Push on Launch arms/resets instead of opening Options; tap on
  // the ARM button does the same; body tap elsewhere does nothing
  // (LAUNCH is a top-menu section, not a scroll page).
  { UiState u; u.set.mode=kPageLaunch;
    launch_feed(u.launch,u.set,true,0,1000);
    CK(ui_push(u)==kUiLaunchToggle&&!u.menu_open&&
       u.launch.phase==kLaunchReady);
    CK(ui_push(u)==kUiLaunchToggle&&u.launch.phase==kLaunchIdle);
    CK(!ui_touch_main(u,kLaunchArmBtn.x+10,kLaunchArmBtn.y+10)&&
       u.launch.phase==kLaunchReady&&u.set.mode==kPageLaunch);
    CK(!ui_touch_main(u,720,300)&&u.set.mode==kPageLaunch);
    CK(!ui_swipe_main(u,-200,0)&&u.set.mode==kPageLaunch); }
  // Warm-up target + records persist; live-settings mirrors apply.
  { Settings s; s.mode=kPageWarm; s.warm_target=100;
    s.best_ms[1]=3420; char buf[256];
    serialize_settings(s,buf,sizeof buf);
    Settings r=parse_settings(buf);
    CK(r.mode==kPageWarm&&r.warm_target==100&&r.best_ms[1]==3420);
    r=parse_settings("mode=launch\nwarm_target=999\nbest_60=10\n");
    CK(r.mode==kPageLaunch&&r.warm_target==kWarmTargetMax&&
       r.best_ms[0]==0);                          // implausible best dropped
    CK(apply_live_setting(s,"mode","launch")&&s.mode==kPageLaunch);
    CK(apply_live_setting(s,"warm_target","80")&&s.warm_target==80);
    CK(!apply_live_setting(s,"warm_target","85")&&s.warm_target==80);
    UiState u; ui_push(u); ui_wheel(u,3); CK(u.sel==3);
    CK(ui_tilt(u,1)&&u.set.warm_target==95);
    CK(ui_tilt(u,-1)&&u.set.warm_target==90); }
  // Warm-up readiness: colder bank governs, target from OPTIONS.
  CK(warm_status(false,0,false,0,90)==kWarmNoData);
  CK(warm_status(true,40,true,52,90)==kWarmCold);
  CK(warm_status(true,78,true,90,90)==kWarmWarming);
  CK(warm_status(true,104,true,96,90)==kWarmReady);
  CK(warm_status(true,104,true,60,90)==kWarmWarming);  // coolant lags
  CK(warm_status(true,104,false,0,90)==kWarmReady);
  // Dial geometry (Moe: enlarge + thicken): bigger arcs/dials, and
  // they still fit their cards/screen with the gear card clear.
  CK(kFullArcRad>=158&&kRpmArcRad>=184);
  CK(kWarmDialRad>=97&&kWarmTransRad>=112);
  CK(330+kFullArcRad+11<570);        // speed arc clear of gear card
  CK(1110-kFullArcRad-11>870);       // rpm arc clear of gear card
  CK(290-kRpmArcRad-11>88);          // rpm page arc clear of strip
  CK(112+kWarmDialRad+11<=436/2+6);  // warm twin inside its card
  CK(1184+kWarmTransRad+11<1402);    // trans dial inside its card

  // Single/twin-DME detector: a miss counts only when the other DME
  // answered the same cycle; both silent = unknown (twin kept);
  // answering again = present immediately; inconclusive = no evidence.
  { DmeDetector d;
    CK(d.presence[0]==kDmeUnknown&&d.presence[1]==kDmeUnknown);
    for(int i=0;i<10;i++){ d.feed(0,-1,false); d.feed(1,-1,false); }
    CK(d.presence[0]==kDmeUnknown&&d.presence[1]==kDmeUnknown);
    CK(d.miss[0]==0&&d.miss[1]==0);              // both silent: no count
    d.feed(0,1,false); CK(d.presence[0]==kDmePresent);
    for(int i=0;i<kDmeAbsentMisses-1;i++) d.feed(1,-1,true);
    CK(d.presence[1]==kDmeUnknown);              // not yet proven absent
    CK(d.feed(1,-1,true)&&d.presence[1]==kDmeAbsent);
    CK(d.feed(1,1,true)&&d.presence[1]==kDmePresent&&d.miss[1]==0);
    for(int i=0;i<kDmeAbsentMisses;i++) d.feed(1,0,true);
    CK(d.presence[1]==kDmePresent);              // inconclusive: kept
    for(int i=0;i<kDmeAbsentMisses;i++) d.feed(1,-1,false);
    CK(d.presence[1]==kDmePresent);              // other silent: no count
    // Intermittent answers reset the miss streak.
    DmeDetector e; e.feed(0,1,false);
    for(int i=0;i<kDmeAbsentMisses-1;i++) e.feed(1,-1,true);
    e.feed(1,1,true);
    for(int i=0;i<kDmeAbsentMisses-1;i++) e.feed(1,-1,true);
    CK(e.presence[1]==kDmePresent); }
  // Layout decision: Auto single only when one absent + other present;
  // forced Twin/Single win; single bank is 0x12 unless only 0x13 lives.
  { State st; int sb=-1;
    CK(!single_dme_layout(kDmeAuto,st,&sb)&&sb==0);   // unknown: twin
    CK(single_dme_layout(kDmeSingle,st,&sb));
    st.dme_presence[0]=kDmePresent; st.dme_presence[1]=kDmeAbsent;
    CK(single_dme_layout(kDmeAuto,st,&sb)&&sb==0);
    CK(!single_dme_layout(kDmeTwin,st,&sb));
    st.dme_presence[0]=kDmeAbsent; st.dme_presence[1]=kDmePresent;
    CK(single_dme_layout(kDmeAuto,st,&sb)&&sb==1);
    st.dme_presence[1]=kDmeAbsent;
    CK(!single_dme_layout(kDmeAuto,st,&sb));          // both absent: twin
    st.dme_presence[0]=kDmePresent; st.dme_presence[1]=kDmePresent;
    CK(!single_dme_layout(kDmeAuto,st,&sb)); }
  // Single RPM source: that DME only, never the other bank, never an
  // average; car-data fallback when the single DME is not fresh.
  { State st; float out=0; bool cd=false;
    st.bank[0].rpm.valid=true; st.bank[0].rpm.value=3000;
    st.bank[0].rpm.at_ms=1000;
    st.bank[1].rpm.valid=true; st.bank[1].rpm.value=7000;
    st.bank[1].rpm.at_ms=1000;
    CK(effective_rpm(st,1000,&out,&cd,0)&&!cd&&near(out,3000));
    CK(effective_rpm(st,1000,&out,&cd,1)&&!cd&&near(out,7000));
    CK(effective_rpm(st,1000,&out,&cd,-1)&&near(out,7000));  // twin: higher
    st.cd_rpm.valid=true; st.cd_rpm.value=812; st.cd_rpm.at_ms=9000;
    CK(effective_rpm(st,9000,&out,&cd,0)&&cd&&near(out,812)); }
  // DME MODE setting: default Auto, persist round-trip, live mirror,
  // menu row direction-set clamped AUTO->TWIN->SINGLE.
  { Settings s; CK(s.dme_mode==kDmeAuto);
    char buf[256]; s.dme_mode=kDmeSingle;
    serialize_settings(s,buf,sizeof buf);
    CK(parse_settings(buf).dme_mode==kDmeSingle);
    CK(parse_settings("dme_mode=twin\n").dme_mode==kDmeTwin);
    CK(parse_settings("dme_mode=sideways\n").dme_mode==kDmeAuto);
    CK(parse_settings("units=mph\n").dme_mode==kDmeAuto);  // old file
    Settings l;
    CK(apply_live_setting(l,"dme_mode","single")&&l.dme_mode==kDmeSingle);
    CK(!apply_live_setting(l,"dme_mode","single"));        // no change
    CK(!apply_live_setting(l,"dme_mode","both")&&l.dme_mode==kDmeSingle);
    CK(apply_live_setting(l,"dme_mode","auto")&&l.dme_mode==kDmeAuto);
    UiState u; ui_push(u); ui_wheel(u,4); CK(u.sel==4);    // DME MODE row
    CK(ui_tilt(u,1)&&u.set.dme_mode==kDmeTwin);
    CK(ui_tilt(u,1)&&u.set.dme_mode==kDmeSingle);
    CK(!ui_tilt(u,1)&&u.set.dme_mode==kDmeSingle);         // clamped
    CK(ui_tilt(u,-1)&&u.set.dme_mode==kDmeTwin);
    Rect r4=menu_row_rect(4);
    CK(ui_touch_menu(u,r4.x+r4.w-20,r4.y+20)&&u.set.dme_mode==kDmeSingle);
    CK(ui_touch_menu(u,r4.x+20,r4.y+20)&&u.set.dme_mode==kDmeTwin); }
  // Menu geometry: 6 rows fit 1440x540, no overlap, hint below rows.
  CK(kMenuRows==6);
  CK(kMenuPanel.x>=0&&kMenuPanel.y>=0);
  CK(kMenuPanel.x+kMenuPanel.w<=1440&&kMenuPanel.y+kMenuPanel.h<=540);
  for(int i=0;i<kMenuRows;i++){ Rect r=menu_row_rect(i);
    CK(r.y>=kMenuPanel.y&&r.y+r.h<=kMenuPanel.y+kMenuPanel.h-30);
    CK(menu_row_at(r.x+r.w/2,r.y+r.h/2)==i);
    if(i) CK(r.y>=menu_row_rect(i-1).y+menu_row_rect(i-1).h); }
  // Single layout geometry: large RPM dial clear of gear card/screen;
  // warm-up single dial inside its card.
  CK(1110-kRpmArcRad-11>870&&1110+kRpmArcRad+11<=1402);
  CK(218+kWarmTransRad+11<=436);
    // Multi-DID batch parse (0.8.9/0.3.4): fixed lengths + rest block.
  { DidSpec sp[3]={{0x4205,2},{0x5822,1},{0x4000,0}};
    uint8_t ans[64]={0x62,0x42,0x05,0x64,0x00,0x58,0x22,164,
                     0x40,0x00}; memset(ans+10,0,32);
    ans[16]=0x19; ans[17]=0x10;  // rpm raw 6416 (=3208 rpm) at block+6
    size_t offs[3],lens[3];
    CK(parse_multi_did(ans,42,sp,3,offs,lens));
    CK(lens[0]==2&&lens[1]==1&&lens[2]==32);
    CK(near(dec_boost_psi(ans+offs[0],lens[0],baro,2,1).value,
            112*0.1450377f));
    CK(near(dec_oil_temp(ans+offs[1],lens[1],1).value,104));
    CK(near(dec_rpm_4000(ans+offs[2],lens[2],1).value,3208));
    CK(!parse_multi_did(ans,41,sp,2,offs,lens));  // trailing bytes
    uint8_t nrc[]={0x7F,0x22,0x31};
    CK(!parse_multi_did(nrc,3,sp,3,offs,lens));
    uint8_t wrong[]={0x62,0x42,0x06,0x64,0x00};
    CK(!parse_multi_did(wrong,5,sp,1,offs,lens));
    CK(!parse_multi_did(ans,4,sp,3,offs,lens));  // truncated
    CK(did_data_len(0x4205)==2&&did_data_len(0x5822)==1&&
       did_data_len(0x4000)==0); }
  // Slow freshness: 8 s window, no blink between rotation refreshes.
  { Reading sr; sr.valid=true; sr.value=85; sr.at_ms=1000;
    CK(fresh_slow(sr,1000+3750));       // old 3 s window blinked here
    CK(!fresh(sr,1000+3750));
    CK(!fresh_slow(sr,1000+8001)); }    // really dead -> gray
  // Controller top-menu focus (0.3.6): tilt up focus, rotate select,
  // push activate, Back/tilt-down return without exiting.
  { UiState u; CK(!u.top_focus);
    ui_top_open(u); CK(u.top_focus&&u.top_sel==0);
    CK(!ui_wheel(u,1)); CK(u.top_sel==1&&u.set.mode==kPageFull);
    CK(!ui_tilt(u,1)); CK(u.top_sel==2);
    CK(!ui_tilt(u,1)); CK(u.top_sel==2);  // clamp at WARM-UP
    CK(ui_push(u)==kUiChanged);
    CK(!u.top_focus&&u.set.mode==kPageWarm);
    ui_top_open(u); CK(u.top_sel==2);
    CK(ui_back(u)==kUiNone);              // Back returns, no exit
    CK(!u.top_focus&&u.set.mode==kPageWarm);
    ui_top_open(u); ui_wheel(u,-2); CK(u.top_sel==0);
    CK(ui_push(u)==kUiChanged&&u.set.mode==kPageFull);
    // Push on already-active section: no change, focus released.
    ui_top_open(u); CK(ui_push(u)==kUiNone&&!u.top_focus);
    // OPTION clears focus and opens menu; Back then closes menu.
    ui_top_open(u); ui_option_key(u);
    CK(!u.top_focus&&u.menu_open);
    CK(ui_back(u)==kUiCloseMenu&&!u.menu_open);
    // Body controls still work unfocused: wheel pages, tilt sections.
    CK(ui_wheel(u,1)&&u.set.mode==kPageGear);
    CK(ui_tilt(u,1)&&u.set.mode==kPageLaunch);
    CK(ui_push(u)==kUiLaunchToggle);      // push arms on LAUNCH
    CK(ui_back(u)==kUiExitApp); }         // Back exits from body
  // Page-aware diag intervals.
  CK(shift_diag_interval_ms(kPageWarm,false)==0);
  CK(shift_diag_interval_ms(kPageFull,false)==1000);
  CK(shift_diag_interval_ms(kPageGear,false)==1000);
  CK(shift_diag_interval_ms(kPageRpm,false)==1000);
  CK(shift_diag_interval_ms(kPageLaunch,false)==1000);
  CK(shift_diag_interval_ms(kPageWarm,true)==1000);
  // Fast RPM: CDS primary (diag ~1s/req in car log), diag fallback.
  { State st; float out=0; bool cd=false;
    st.bank[0].rpm.valid=true; st.bank[0].rpm.value=3000;
    st.bank[0].rpm.at_ms=1000;
    st.cd_rpm.valid=true; st.cd_rpm.value=3100; st.cd_rpm.at_ms=1400;
    CK(effective_rpm_fast(st,1500,&out,&cd,-1)&&cd&&near(out,3100));
    CK(effective_rpm_fast(st,2300,&out,&cd,-1)&&cd&&near(out,3100));
    CK(effective_rpm_fast(st,2500,&out,&cd,-1)&&!cd&&near(out,3000)); }

  // CritDamp step response: monotonic, no overshoot, fast settle.
  { CritDamp cd; CK(near(cd.update(0,true,0,80),0));  // first snaps
    float prev=0; bool mono=true,over=false;
    for(uint64_t t=16;t<=400;t+=16){ float x=cd.update(20,true,t,80);
      if(x<prev-0.001f)mono=false; if(x>20.001f)over=true; prev=x; }
    CK(mono&&!over); CK(prev>19.9f);          // settled by 400 ms
    CritDamp cd2; cd2.update(0,true,0,80);
    CK(cd2.update(20,true,100,80)>14);        // ~71% in 100 ms, no lag
    CK(cd2.update(20,true,116,80)<20);        // still easing, not a jump
    // Reversal mid-flight: no overshoot past the new target.
    CritDamp cd3; cd3.update(0,true,0,80); cd3.update(20,true,50,80);
    float mn=99; for(uint64_t t=66;t<=600;t+=16){
      float x=cd3.update(5,true,t,80); if(x<mn)mn=x; }
    CK(mn>=4.999f);
    // Invalid resets; >1 s gap snaps (page/menu switch).
    CritDamp cd4; cd4.update(10,true,0,80);
    cd4.update(10,false,16,80); CK(near(cd4.update(3,true,32,80),3));
    CK(near(cd4.update(9,true,5000,80),9)); }

  // Raw lamps: smoothed state at 4000, raw at 6900 -> flash + strip
  // react immediately even though the blue arc is still easing.
  { State disp=sim_shift(), raw=sim_shift();
    disp.cd_rpm.value=4000; disp.bank[0].rpm.value=4000;
    disp.bank[1].rpm.value=4000;
    raw.cd_rpm.value=6900; raw.bank[0].rpm.value=6900;
    raw.bank[1].rpm.value=6900;
    UiState u; static FB fr,fn;
    render_shift(fr,disp,0,u,&raw);       // flash frame (t=0 phase)
    render_shift(fn,disp,0,u);            // smoothed only: no flash
    int diff=0; for(int y=0;y<FB::H;y++)for(int x=0;x<FB::W;x++)
      if(memcmp(fr.px[y][x],fn.px[y][x],3))diff++;
    CK(diff>1000); }  // crimson frame + full strip from raw
  printf("%d/%d passed\n",total-fails,total); return fails?1:0; }
