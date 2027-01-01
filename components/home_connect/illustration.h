#pragma once
#include "home_connect.h"
#include "model.h"
#include <algorithm>
#include <cmath>

namespace esphome::home_connect {

// One drawable per illustrated tile. All coordinates use a 100-unit square.
// No frame buffers, image assets, independent timers or HA requests.
struct Illustration {
  lv_obj_t *obj{};
  Device device = Device::UNKNOWN;
  int stage = -1, percent = -1;
  bool motion = false, open = false, done = false;
  uint32_t last = 0, frame = 0;

  void create(lv_obj_t *parent) {
    obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(obj, [](lv_event_t *event) {
      static_cast<Illustration *>(lv_event_get_user_data(event))->draw(event);
    }, LV_EVENT_DRAW_MAIN, this);
  }

  void tick(uint32_t now, uint8_t busy) {
    if (!motion || now - last < (busy ? 300u : 100u) || !lv_obj_is_visible(obj)) return;
    last = now;
    frame = (frame + 1) % 1200;
    lv_obj_invalidate(obj);
  }

  void draw(lv_event_t *event) const {
    namespace ui = tessera::ui;
    lv_area_t bounds;
    lv_obj_get_coords(obj, &bounds);
    auto *layer = lv_event_get_layer(event);
    const float scale = lv_obj_get_width(obj) / 100.f;
    auto px = [scale](float v) { return static_cast<int>(std::lround(v * scale)); };
    auto rect = [&](float x, float y, float w, float h, float radius, lv_color_t color, int opacity=LV_OPA_COVER) {
      lv_area_t area;
      area.x1 = bounds.x1 + px(x);
      area.y1 = bounds.y1 + px(y);
      area.x2 = bounds.x1 + std::max(px(x), px(x+w)-1);
      area.y2 = bounds.y1 + std::max(px(y), px(y+h)-1);
      lv_draw_rect_dsc_t d;
      lv_draw_rect_dsc_init(&d);
      d.bg_color = color;
      d.bg_opa = opacity;
      d.radius = px(radius);
      lv_draw_rect(layer, &d, &area);
    };
    auto dot = [&](float x, float y, float r, lv_color_t c) { rect(x-r,y-r,2*r,2*r,r,c); };
    auto stroke = [&](float x, float y, float u, float v, float width, lv_color_t color, int opacity=255) {
      lv_draw_line_dsc_t d;
      lv_draw_line_dsc_init(&d);
      d.p1.x = bounds.x1 + x*scale;
      d.p1.y = bounds.y1 + y*scale;
      d.p2.x = bounds.x1 + u*scale;
      d.p2.y = bounds.y1 + v*scale;
      d.round_start = d.round_end = 1;
      d.width = std::max(1,px(width));
      d.color = color;
      d.opa = opacity;
      lv_draw_line(layer,&d);
    };
    const bool small = scale < 0.9f;
    constexpr float tau = 6.28318531f;
    const auto ink = ui::color(theme::INK), paper = ui::color(theme::CARD);
    const auto shell = lv_color_mix(ink,paper,22), rim = lv_color_mix(ink,paper,78);
    const auto glass = ui::color(theme::INSTRUMENT), light = ui::color(theme::INSTRUMENT_INK);
    const auto blue = ui::color(theme::MARK_BLUE), glow = ui::color(theme::INSTRUMENT_GLOW);
    const auto green = ui::color(theme::MARK_GREEN);
    const auto signal = done ? green : stage >= 0 ? glow : ui::color(theme::INSTRUMENT_LINE);
    rect(17,91,12,6,2,rim);
    rect(71,91,12,6,2,rim);
    rect(9,3,82,91,8,rim);
    rect(10,4,80,89,7,shell);
    rect(14,9,23,9,2,paper);
    dot(48,13,6,rim);
    dot(48,13,4,paper);
    rect(61,8,23,11,2,glass);
    rect(65,12,9,2,1,signal);
    dot(79,13,1.5f,signal);
    rect(10,22,80,1,0,rim);
    if (device == Device::WASHER) {
      dot(50,57,33,rim);
      if (percent > 0) {
        lv_draw_arc_dsc_t arc;
        lv_draw_arc_dsc_init(&arc);
        arc.center.x = bounds.x1 + px(50);
        arc.center.y = bounds.y1 + px(57);
        arc.radius = std::max(1,px(33));
        arc.width = std::max(1,px(4));
        arc.start_angle = percent == 100 ? 0 : 270;
        arc.end_angle = percent == 100 ? 360 : (270 + percent * 360 / 100) % 360;
        arc.color = done ? green : blue;
        arc.rounded = true;
        lv_draw_arc(layer,&arc);
      }
      dot(50,57,28,paper);
      dot(50,57,25,glass);
      if (open) {
        rect(3,31,24,52,12,rim);
        rect(6,35,17,44,8,shell);
      } else if (stage >= 0) {
        const bool spin = stage == 2;
        const float turn = tau*(frame%40)/40;
        const float angle = spin ? turn*3 : turn;
        const auto lining = lv_color_mix(light,glass,85);
        if (!small) {
          for (int i=0; i<16; ++i) {
            const float a = angle + i*tau/16;
            dot(50+23*std::cos(a),57+23*std::sin(a),0.85f,lining);
          }
        }
        // Folded garments lift with the drum, then drop into the lower half.
        // On spin they stay pressed against the wall, leaving the centre clear.
        const lv_color_t cloth[] = {ui::color(theme::MARK_AMBER),green,blue,
                                    ui::color(theme::MARK_PURPLE),lv_color_mix(blue,light,66)};
        const int count = small ? 6 : 10;
        for (int i=0; i<count; ++i) {
          const float a = angle + i*2.399963f + (spin ? 0.f : 0.48f*std::sin(turn+i));
          const float r = spin ? 17.f : 10.f + 3.f*std::sin(2*turn+i);
          const float x = 50 + r*std::cos(a);
          const float y = 57 + (spin ? 0.f : 5.f) + r*std::sin(a);
          const float roll = spin ? a+tau/4 : a+turn+i;
          const float dx = 3.6f*std::cos(roll), dy = 3.6f*std::sin(roll);
          const auto color = cloth[i%5];
          stroke(x-dx,y-dy,x+dx,y+dy,7,color);
          if (!small) dot(x+0.6f*dx-dy*0.65f,y+0.6f*dy+dx*0.65f,3.2f,color);
        }
        if (!spin) {
          // A shallow wave with a higher waterline and less foam during rinse.
          const auto foam = lv_color_mix(blue,light,40);
          const int strips = small ? 10 : 22;
          const float step = 44.f/strips;
          for (int i=0; i<strips; ++i) {
            const float x = -22 + (i+0.5f)*step;
            const float bottom = 57 + std::sqrt(24*24-x*x);
            const float y = (stage == 1 ? 57.f : 63.f) + 1.5f*std::sin(x/5 + 2*turn);
            rect(50+x-step/2,y,step,bottom-y,0,blue,142);
            if (i%2 == 0) dot(50+x,y,stage == 1 ? 1.f : 1.3f+(i%3)*0.45f,foam);
          }
        }
      }
    } else {
      rect(15,27,70,55,5,glass);
      if (stage >= 0 || open || done) {
        const auto china = lv_color_mix(blue,light,68);
        const auto steel = lv_color_mix(light,glass,145);
        const auto water = lv_color_mix(blue,light,175);
        for (int i=0; i<5; ++i) rect(20+i*13,32,8,11,2,i%2 ? china : light);
        for (int i=0; i<7; ++i) stroke(22+i*9,56,24+i*9,69,6,i%2 ? china : light);
        for (int y : {44,72}) {
          rect(18,y,64,2,1,steel);
          if (!small) for (int i=0; i<9; ++i) rect(21+i*7,y-3,1,5,0,steel);
        }
        if (stage >= 0 && stage < 2 && !open) {
          // Two arms seen from the front. Each jet starts at its own nozzle.
          for (int row=0; row<2; ++row) {
            const float y = row ? 77 : 49;
            const float k = std::cos(tau*(frame%30)/30 + row*0.65f);
            const float arm = 23*k;
            stroke(50-arm,y,50+arm,y,2.4f,china);
            dot(50,y,2.4f,light);
            for (int i=-4; i<=4; i+=small ? 2 : 1) {
              const float f = ((frame*5+(i+4)*11+row*7)%30)/30.f;
              const float x = 50+i*(5*k+2*f);
              const float h = y-f*(row ? 20 : 18);
              stroke(x,h,x-i*0.32f,h+2.6f,1.3f,water);
              if (!small && i%2 == 0) dot(x+1.6f,h-1,0.8f,china);
            }
          }
        } else if (stage == 2 && !open) {
          for (int i=0; i<5; i+=small ? 2 : 1) {
            const float f = ((frame+i*7)%30)/30.f;
            const float y = 76-28*f;
            const float x = 26+12*i;
            const int opacity = static_cast<int>(220*std::sin(tau*0.5f*f));
            float prev = x;
            for (int j=1; j<=6; ++j) {
              const float next = x+2.3f*std::sin(j*tau/6 + f*tau);
              stroke(prev,y-3*(j-1),next,y-3*j,1.6f,china,opacity);
              prev = next;
            }
          }
        }
      } else {
        rect(15,27,70,55,5,shell);
        rect(32,31,36,4,2,rim);
      }
      if (open) rect(5,73,90,16,5,rim);
      if (percent >= 0) {
        rect(17,85,66,4,2,rim);
        if (percent) rect(17,85,66.f*percent/100,4,2,done ? green : blue);
      }
    }
    if (done) {
      dot(74,38,12,green);
      rect(72,30,4,16,2,light);
      rect(66,36,16,4,2,light);
      dot(88,26,3,green);
    }
  }
};
}  // namespace esphome::home_connect
