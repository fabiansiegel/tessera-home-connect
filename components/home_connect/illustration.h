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
    auto rect = [&](float x, float y, float w, float h, float radius, lv_color_t color) {
      lv_area_t area;
      area.x1 = bounds.x1 + px(x);
      area.y1 = bounds.y1 + px(y);
      area.x2 = bounds.x1 + std::max(px(x), px(x+w)-1);
      area.y2 = bounds.y1 + std::max(px(y), px(y+h)-1);
      lv_draw_rect_dsc_t d;
      lv_draw_rect_dsc_init(&d);
      d.bg_color = color;
      d.bg_opa = LV_OPA_COVER;
      d.radius = px(radius);
      lv_draw_rect(layer, &d, &area);
    };
    auto dot = [&](float x, float y, float r, lv_color_t c) { rect(x-r,y-r,2*r,2*r,r,c); };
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
        const float angle = (frame % 40) * (stage == 2 ? 0.78539816f : 0.15707963f);
        const lv_color_t cloth[] = {blue,light,ui::color(theme::MARK_PURPLE),ui::color(theme::MARK_AMBER)};
        for (int i=0; i<4; ++i) {
          float a = angle + i * 1.57079633f;
          dot(50+13*std::cos(a),57+13*std::sin(a),9,cloth[i]);
          if (stage == 2) dot(50+23*std::cos(a),57+23*std::sin(a),1.5f,light);
        }
        if (stage != 2) {
          rect(31,63,38,10,5,blue);
          rect(37,69,26,8,4,blue);
          for (int i=0; i<6; ++i)
            dot(34+i*6,63+2*std::sin(angle*2+i),stage == 1 ? 1.5f : 3.f,light);
        }
      }
    } else {
      rect(15,27,70,55,5,glass);
      if (stage >= 0 || open || done) {
        for (int i=0; i<4; ++i) {
          rect(21+i*15,34,11,12,2,light);
          rect(23+i*15,35,7,9,1,lv_color_mix(blue,light,80));
          rect(22+i*15,54,10,21,5,light);
        }
        rect(18,47,64,2,1,rim);
        rect(18,73,64,3,1,rim);
        if (stage >= 0 && !open) {
          for (int i=0; i<5; ++i) {
            for (int j=0; j<3; ++j) {
              float y = 71 - (frame * (stage == 2 ? 1 : 3) + i*7 + j*13) % 39;
              float x = 20 + i*15 + (stage == 2 ? 2*std::sin(y/5) : (i-2)*(71-y)/24);
              rect(x-1,y,2,stage == 2 ? 7 : 4,1,stage == 2 ? light : blue);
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
