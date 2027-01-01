#include "home_connect.h"
#include "esphome/core/hal.h"
#include "illustration.h"

#include <algorithm>
#include <cstdio>
#include <string>

namespace esphome::home_connect {
using tessera::Font;
using tessera::Tone;
namespace ui = tessera::ui;

namespace {
void box(lv_obj_t *obj, int x, int y, int w, int h) {
  lv_obj_set_pos(obj, x, y);
  lv_obj_set_size(obj, std::max(1, w), std::max(1, h));
}
void visible(lv_obj_t *obj, bool yes) {
  if (yes) lv_obj_remove_flag(obj, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
}
Font fitting(const std::string &text, int w, int h, Font largest) {
  for (Font f : {Font::VALUE, Font::HEADLINE, Font::TITLE, Font::BODY_LARGE, Font::BODY}) {
    if (static_cast<int>(f) < static_cast<int>(largest)) continue;
    if (ui::line_height(f) <= h && ui::text_width(text, f) <= w) return f;
  }
  return Font::BODY;
}
std::string value(JsonObjectConst e, const char *key) { return e[key]["state"] | ""; }
bool is_set(JsonObjectConst options, const char *key) {
  const char *s = options[key] | "";
  return *s != 0;
}
}  // namespace

class ApplianceTile : public tessera::Tile {
 public:
  explicit ApplianceTile(HomeConnect *plugin) : plugin_(plugin) {}
  ~ApplianceTile() override {
    if (!picture_.obj) return;
    auto &list = plugin_->pictures;
    list.erase(std::remove(list.begin(), list.end(), &picture_), list.end());
  }

  void create(const tessera::TileContext &c) override {
    width_ = c.width;
    height_ = c.height;
    wide_ = c.columns >= 2 && c.rows == 1;
    detail_ = c.rows >= 2;
    snprintf(name_, sizeof(name_), "%s", c.name ? c.name : "");
    const std::string kind = c.options["appliance_type"] | "auto";
    fixed_ = kind == "washer" ? Device::WASHER : kind == "dishwasher" ? Device::DISHWASHER : Device::UNKNOWN;
    washer_options_ = is_set(c.options, "detergent1") || is_set(c.options, "detergent2");
    dishwasher_options_ = is_set(c.options, "salt") || is_set(c.options, "rinse_aid");
    const char *unit = c.options["duration_unit"] | "auto";
    snprintf(unit_, sizeof(unit_), "%s", unit);
    program_on_ = c.options["show_program"] | true;
    phase_on_ = c.options["show_phase"] | true;
    progress_on_ = c.options["show_progress"] | true;
    end_on_ = c.options["show_end"] | true;
    warnings_on_ = c.options["show_warnings"] | true;

    const std::string style = c.options["display_style"] | "auto";
    finish_ = style == "finish";
    animate_ = c.options["animate"] | true;
    if (style == "illustration") {
      picture_.create(c.parent);
      plugin_->pictures.push_back(&picture_);
      if (detail_ && c.columns >= 2) {
        for (int i=0; i<3; ++i) {
          marks_[i] = ui::block(c.parent, theme::TRACK);
          stages_[i] = ui::label(c.parent, Font::BODY, theme::MUTED);
        }
      }
    }
    icon_ = ui::label(c.parent, Font::ICON_SMALL, theme::ACCENT);
    title_ = ui::label(c.parent, Font::TITLE, theme::INK);
    summary_ = ui::label(c.parent, Font::BODY, theme::MUTED);
    hero_ = ui::label(c.parent, Font::VALUE, theme::INK);
    percentage_ = ui::label(c.parent, Font::BODY, theme::INK);
    foot_ = ui::label(c.parent, Font::BODY, theme::MUTED);
    extra_ = ui::label(c.parent, Font::BODY, theme::MUTED);
    warning_ = ui::label(c.parent, Font::BODY, theme::INK);
    track_ = ui::block(c.parent, theme::TRACK);
    fill_ = ui::block(c.parent, theme::ACCENT);
    lv_obj_set_style_radius(track_, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_radius(fill_, LV_RADIUS_CIRCLE, 0);

    if (style == "ring" || (detail_ && (style == "auto" || style == "illustration"))) {
      ring_ = lv_arc_create(c.parent);
      lv_obj_remove_flag(ring_, LV_OBJ_FLAG_CLICKABLE);
      lv_obj_remove_flag(ring_, LV_OBJ_FLAG_SCROLLABLE);
      lv_obj_remove_style(ring_, nullptr, LV_PART_KNOB);
      lv_arc_set_range(ring_, 0, 100);
      lv_arc_set_bg_angles(ring_, 0, 360);
      lv_arc_set_rotation(ring_, 270);
      lv_obj_set_style_arc_rounded(ring_, true, LV_PART_MAIN);
      lv_obj_set_style_arc_rounded(ring_, true, LV_PART_INDICATOR);
      lv_obj_set_style_bg_opa(ring_, LV_OPA_TRANSP, LV_PART_MAIN);
    }
  }

  void on_state(JsonObjectConst data) override {
    JsonObjectConst e = data["entities"];
    status_ = operation(value(e, "operation"));
    const std::string connection = normalize(value(e, "connection"));
    if (connection == "off") status_ = Status::UNKNOWN;
    open_ = door_open(value(e, "door"));
    std::string unit = unit_;
    if (unit == "auto") unit = e["remaining"]["attributes"]["unit_of_measurement"] | "";
    seconds_ = remaining_seconds(value(e, "remaining"), normalize(unit));
    progress_ = progress_percent(value(e, "progress"));
    const std::string program = value(e, "program");
    const std::string phase = value(e, "phase");
    const auto inferred = infer_device(program, phase, washer_options_, dishwasher_options_);
    if (inferred != Device::UNKNOWN) detected_ = inferred;
    program_key_ = program_key(program);
    phase_key_ = phase_key(phase);
    warning_bits_ = 0;
    if (status_ != Status::UNKNOWN) {
      if (low_supply(value(e, "error")) || status_ == Status::ERROR) warning_bits_ |= ERROR;
      if (status_ == Status::ATTENTION) warning_bits_ |= ATTENTION;
      if (low_supply(value(e, "salt"))) warning_bits_ |= SALT;
      if (low_supply(value(e, "rinse_aid"))) warning_bits_ |= RINSE;
      if (low_supply(value(e, "detergent1"))) warning_bits_ |= DOS1;
      if (low_supply(value(e, "detergent2"))) warning_bits_ |= DOS2;
      const std::string msg = suffix(normalize(value(e, "message")));
      if (message_attention(msg)) warning_bits_ |= MESSAGE;
    }
    deadline_.update(status_, open_, seconds_, tessera::epoch());
    paint(tessera::epoch());
  }

  void on_tick(uint32_t now) override {
    deadline_.update(status_, open_, seconds_, now);
    const bool end_visible = end_on_ && now && deadline_.end > now;
    if (end_visible != last_end_visible_) paint(now);
  }
  void on_theme() override { paint(tessera::epoch()); }

 private:
  enum Warning : unsigned { ERROR=1, ATTENTION=2, SALT=4, RINSE=8, DOS1=16, DOS2=32, MESSAGE=64 };
  HomeConnect *plugin_;
  Illustration picture_;
  bool finish_=false;
  bool animate_=true;
  lv_obj_t *marks_[3]{}, *stages_[3]{};
  int width_=0, height_=0;
  bool wide_=false, detail_=false, open_=false, last_end_visible_=false;
  bool washer_options_=false, dishwasher_options_=false;
  bool program_on_=true, phase_on_=true, progress_on_=true, end_on_=true, warnings_on_=true;
  char name_[129]{}, unit_[8]{};
  Device fixed_=Device::UNKNOWN, detected_=Device::UNKNOWN;
  Status status_=Status::UNKNOWN;
  int seconds_=-1, progress_=-1;
  unsigned warning_bits_=0;
  const char *program_key_="", *phase_key_="";
  Deadline deadline_;
  lv_obj_t *icon_{}, *title_{}, *summary_{}, *hero_{}, *percentage_{}, *foot_{}, *extra_{}, *warning_{};
  lv_obj_t *track_{}, *fill_{}, *ring_{};

  const char *tr(const char *key) const { return plugin_->text(key); }
  std::string joined(const std::string &a, const std::string &b) const {
    return a.empty() ? b : b.empty() ? a : a + " · " + b;
  }
  std::string left() const {
    const int minutes = minutes_left(seconds_);
    if (minutes < 60) return tessera::format(tr("time_minutes"), minutes);
    char rest[4];
    snprintf(rest, sizeof(rest), "%02d", minutes % 60);
    return tessera::fill(tessera::fill(tr("time_hours"), "h", std::to_string(minutes / 60)).c_str(), "m", rest);
  }
  std::string warning_text() const {
    if (!warnings_on_ || !warning_bits_) return "";
    const Mapping items[] = {
      {"error", "warn_error"}, {"attention", "attention"}, {"salt","warn_salt"},
      {"rinse","warn_rinse"}, {"dos1","warn_dos1"}, {"dos2","warn_dos2"}, {"message","warn_message"}
    };
    unsigned bits[] = {ERROR, ATTENTION, SALT, RINSE, DOS1, DOS2, MESSAGE};
    std::string text;
    int count = 0;
    for (unsigned i=0; i<7; ++i) {
      if (!(warning_bits_ & bits[i])) continue;
      if (count++ == 0) text = tr(items[i].key);
    }
    if (count > 1) text += " +" + std::to_string(count - 1);
    return text;
  }
  void label(lv_obj_t *obj, const std::string &s, Font f, int x, int y, int w, int h) {
    visible(obj, !s.empty() && w > 0 && h >= ui::line_height(f));
    if (s.empty() || w <= 0 || h < ui::line_height(f)) return;
    ui::set_font(obj, f);
    ui::set_text(obj, s);
    box(obj, x, y, w, ui::line_height(f));
  }
  void illustrated(Device kind, const std::string &title, const std::string &hero,
                   const std::string &warning, const std::string &context, const std::string &program,
                   const std::string &end, int percent, int gap, int line) {
    auto &pic = picture_;
    pic.device = kind;
    pic.open = open_ && status_ != Status::UNKNOWN;
    pic.done = status_ == Status::FINISHED && !pic.open;
    pic.percent = pic.open ? -1 : percent;
    pic.stage = !open_ && (status_ == Status::RUNNING || status_ == Status::PAUSED)
        ? stage_for(kind, phase_key_) : -1;
    pic.motion = moving(status_, open_, pic.stage, animate_) && !(warning_bits_ & ERROR);
    int h = height_;
    const bool tall = detail_ && height_ > width_ && h >= 4*line + 2*gap;
    const bool exact = kind == Device::WASHER ? (pic.stage >= 0 && std::string(phase_key_) != "f_prewash")
        : (std::string(phase_key_) != "f_prerinse" && std::string(phase_key_) != "f_rinsing");
    const bool strip = exact && marks_[0] && phase_on_ && pic.stage >= 0 && h >= 7*line + 5*gap;
    if (strip) {
      const char *washer[] = {"f_washing", "f_rinsing", "f_spin"};
      const char *dish[] = {"f_mainwash", "f_finalrinse", "f_drying"};
      const auto keys = kind == Device::WASHER ? washer : dish;
      int span = (width_-2*gap)/3;
      bool fits = true;
      for (int i=0; i<3; ++i) fits &= ui::text_width(tr(keys[i]), Font::BODY) <= span;
      if (fits) {
        h -= line + 3*gap;
        for (int i=0; i<3; ++i) {
          int x = i*(span+gap);
          const bool current = i == pic.stage;
          box(marks_[i], x, h+gap, span, gap);
          ui::set_fill(marks_[i], Tone::NORMAL, current ? theme::ACCENT : theme::TRACK);
          visible(marks_[i],true);
          const std::string text = tr(keys[i]);
          const int w = ui::text_width(text,Font::BODY);
          ui::set_color(stages_[i], current ? theme::INK : theme::MUTED);
          label(stages_[i], text, Font::BODY, x+(span-w)/2, height_-line, w, line);
        }
      }
    }
    // Reserve room for the name and reading before allocating the picture.
    const int reserve_text = std::max(ui::text_width(hero, Font::BODY), ui::text_width(title, Font::BODY));
    const int room = std::max(width_/4, width_-reserve_text-2*gap);
    const int size = tall ? std::min({width_, h*46/100, h-2*line-2*gap}) : std::min({h,width_*40/100,room});
    // A wide warning can use a row below both columns on small landscape screens.
    const int column = tall ? width_ : width_ - size - 2*gap;
    const int warning_width = ui::text_width(warning, Font::BODY);
    const bool across = !tall && warning_width > column && warning_width <= width_
        && h >= std::max(size, 2*line+gap) + line + gap;
    if (across) {
      label(warning_, warning, Font::BODY, (width_-warning_width)/2, h-line, warning_width, line);
      h -= line+gap;
    }
    const std::string local_warning = across ? "" : warning;
    box(pic.obj, tall ? (width_-size)/2 : 0, tall ? 0 : (h-size)/2, size, size);
    visible(pic.obj,true);
    lv_obj_invalidate(pic.obj);
    const int x = tall ? 0 : size + 2*gap;
    const int w = width_-x;
    const int top = tall ? size + gap : 0;
    const int space = h-top;
    const int wanted = (!local_warning.empty() ? 1 : 0) + (!context.empty() ? 1 : 0);
    const int reserve = std::min(wanted, (space-2*line-gap)/(line+gap)) * (line+gap);
    const Font big = fitting(hero,w,space-line-gap-reserve,Font::VALUE);
    const int bh = ui::line_height(big);
    int used = line + gap + bh;
    lv_obj_t *rows[] = {warning_,summary_,foot_,extra_,percentage_};
    std::string text[] = {local_warning,context,end,program,percent >= 0 ? std::to_string(percent)+"%" : ""};
    for (auto &row : text) {
      if (row.empty() || used+gap+line > space || ui::text_width(row,Font::BODY) > w) row.clear();
      else used += gap+line;
    }
    int y = top + std::max(0,(space-used)/2);
    auto put = [&](lv_obj_t *obj, const std::string &str, Font font) {
      int width = tall ? std::min(w,ui::text_width(str,font)) : w;
      label(obj,str,font,x+(w-width)/2,y,width,ui::line_height(font));
      y += ui::line_height(font)+gap;
    };
    // Give the name the native title weight only when it costs no information.
    const bool alert = !local_warning.empty() && text[0].empty();
    const int extra = ui::line_height(Font::TITLE)-line;
    const bool strong = !alert && ui::text_width(title,Font::TITLE) <= w && used+extra <= space;
    if (strong) y = top + (space-used-extra)/2;
    ui::set_color(title_,theme::MUTED);
    put(title_, alert ? local_warning : title, strong ? Font::TITLE : Font::BODY);
    put(hero_,hero,big);
    for (int i=0; i<5; ++i) if (!text[i].empty()) put(rows[i],text[i],Font::BODY);
  }

  void paint(uint32_t now) {
    if (!hero_) return;
    const Device kind = fixed_ == Device::UNKNOWN ? detected_ : fixed_;
    const std::string title = *name_ ? name_ : tr(kind == Device::WASHER ? "washer" : kind == Device::DISHWASHER ? "dishwasher" : "appliance");
    const bool running = active(status_);
    const bool timed = show_remaining(status_, open_, seconds_);
    const bool good = status_ == Status::FINISHED;
    const std::string warning = warning_text();
    ui::set_card_color(tessera::CardColor::NONE);
    ui::set_color(icon_, theme::INK);
    ui::set_color(hero_, theme::INK);
    ui::set_color(warning_, theme::INK);
    const auto progress_role = theme::ACCENT;
    const std::string state = tr(open_ && status_ != Status::UNKNOWN ? "door_open" : status_key(status_));
    std::string hero = timed ? left() : state;
    const std::string prog = (running && program_on_ && *program_key_) ? tr(program_key_) : "";
    const std::string phase = (running && phase_on_ && *phase_key_) ? tr(phase_key_) : "";
    last_end_visible_ = end_on_ && now && deadline_.end > now;
    const std::string end = last_end_visible_
      ? tessera::fill(tr("end_at"), "time", tessera::clock_text(deadline_.end)) : "";
    const bool has_progress = progress_on_ && !open_ && (timed || good) && (good || progress_ >= 0);
    const int p = good ? 100 : std::max(0, progress_);
    const std::string pct = has_progress ? std::to_string(p) + "%" : "";

    const int gap = std::max(2, ui::px(4));
    const int body_h = ui::line_height(Font::BODY);
    if (finish_ && last_end_visible_) hero = tessera::clock_text(deadline_.end);
    if (picture_.obj) {
      for (auto *obj : {icon_, title_, summary_, hero_, percentage_, foot_, extra_, warning_, track_, fill_,
                        ring_, picture_.obj, marks_[0], marks_[1], marks_[2], stages_[0], stages_[1], stages_[2]})
        if (obj) visible(obj, false);
      picture_.motion = false;
      if (kind != Device::UNKNOWN && width_ >= 5*body_h && height_ >= 2*body_h + gap) {
        illustrated(kind, title, hero, warning, timed && status_ != Status::RUNNING ? state : phase,
                    prog, end, has_progress ? p : -1, gap, body_h);
        return;
      }
    }
    const int head_h = std::max(ui::line_height(Font::TITLE), ui::line_height(Font::ICON_SMALL));
    const int icon_w = ui::line_height(Font::ICON_SMALL) + gap;
    const int header_h = std::min(head_h, height_ / 3);
    const char *symbol = !warning.empty() ? "\U000F002A" : kind == Device::WASHER ? "\U000F072A" : kind == Device::DISHWASHER ? "\U000F0AAC" : "\U000F0150";
    label(icon_, symbol, Font::ICON_SMALL, 0, 0, icon_w, header_h);
    const bool show_header_icon = header_h >= ui::line_height(Font::ICON_SMALL) && width_ > icon_w * 2;
    visible(icon_, show_header_icon);
    const int name_x = show_header_icon ? icon_w : 0;
    const std::string sub = joined(prog, phase);
    int headline_w = width_ - name_x;
    // In a wide tile the program can live beside the heading, provided both fit.
    const int sub_w = ui::text_width(sub, Font::BODY);
    const Font candidate = fitting(title, headline_w, header_h, Font::TITLE);
    const bool side = wide_ && !sub.empty() && ui::text_width(title, candidate) + sub_w + gap <= headline_w;
    if (side) headline_w -= sub_w + gap;
    label(title_, title, fitting(title, headline_w, header_h, Font::TITLE), name_x, 0, headline_w, header_h);
    label(summary_, side ? sub : "", Font::BODY, width_ - sub_w, 0, sub_w, header_h);

    // Priorities: the device name, large answer, any warning, then progress
    // and optional detail. Never allocate a row that cannot fit.
    const int bar_h = std::max(3, ui::px(5));
    const int hero_top = header_h + gap;
    int bottom = height_;
    visible(warning_, false);
    visible(foot_, false);
    visible(extra_, false);
    visible(track_, false);
    visible(fill_, false);
    visible(percentage_, false);
    if (ring_) visible(ring_, false);

    const int minimum_hero = ui::line_height(Font::TITLE);
    if (!warning.empty() && bottom - hero_top >= minimum_hero + body_h + gap) {
      bottom -= body_h;
      label(warning_, warning, Font::BODY, 0, bottom, width_, body_h);
      bottom -= gap;
    }
    const std::string secondary = finish_ && last_end_visible_ ? left() : end;
    const std::string compact_info = (!timed || status_ != Status::RUNNING) ? (timed ? state : "") :
        (!side && !sub.empty() ? sub : "");
    std::string foot = detail_ ? joined(prog, phase) : compact_info;
    const std::string detail_context = timed && status_ != Status::RUNNING ? state : secondary;
    if (wide_ && end_on_ && !end.empty()) foot = joined(foot, secondary);
    if (detail_ && !detail_context.empty() && bottom - hero_top >= minimum_hero + 2 * (body_h + gap)) {
      bottom -= body_h;
      label(extra_, detail_context, Font::BODY, 0, bottom, width_, body_h);
      bottom -= gap;
    } else if (detail_ && timed && status_ != Status::RUNNING) {
      foot = state;
    }
    if (!foot.empty() && bottom - hero_top >= minimum_hero + body_h + gap) {
      bottom -= body_h;
      label(foot_, foot, Font::BODY, 0, bottom, width_, body_h);
      bottom -= gap;
    }
    // A taller tile gets a ring and the rest of the width goes to the time.
    const int available = bottom - hero_top;
    const int ring_size = std::min(available, width_ / 3);
    const bool use_ring = ring_ && has_progress && ring_size >= 2 * body_h + gap;
    if (use_ring) {
      const int x = width_ - ring_size;
      box(ring_, x, hero_top + (available - ring_size) / 2, ring_size, ring_size);
      const int thickness = std::max(3, ui::px(6));
      lv_obj_set_style_arc_width(ring_, thickness, LV_PART_MAIN);
      lv_obj_set_style_arc_width(ring_, thickness, LV_PART_INDICATOR);
      lv_obj_set_style_arc_color(ring_, ui::color(theme::TRACK), LV_PART_MAIN);
      lv_obj_set_style_arc_color(ring_, ui::color(progress_role), LV_PART_INDICATOR);
      lv_arc_set_value(ring_, p);
      visible(ring_, true);
      const int pw = ui::text_width(pct, Font::BODY);
      label(percentage_, pct, Font::BODY, x + (ring_size - pw) / 2,
            hero_top + (available - body_h) / 2, pw, body_h);
    } else if (has_progress && bottom - hero_top >= minimum_hero + bar_h + gap) {
      bottom -= bar_h;
      box(track_, 0, bottom, width_, bar_h);
      box(fill_, 0, bottom, std::max(1, width_ * p / 100), bar_h);
      ui::set_fill(fill_, Tone::NORMAL, progress_role);
      visible(track_, true);
      visible(fill_, p > 0);
      bottom -= gap;
    }
    const int hero_h = std::max(1, bottom - hero_top);
    int hero_w = use_ring ? width_ - ring_size - gap : width_;
    if (!use_ring && has_progress && hero_h >= body_h) {
      const int pw = ui::text_width(pct, Font::BODY);
      // The percentage must not make the main reading smaller unnecessarily.
      if (pw + gap < width_ / 3 && ui::text_width(hero, Font::TITLE) <= width_ - pw - gap) {
        hero_w -= pw + gap;
        label(percentage_, pct, Font::BODY, width_ - pw, hero_top + (hero_h - body_h) / 2, pw, body_h);
      }
    }
    const Font hero_font = fitting(hero, hero_w, hero_h, Font::VALUE);
    label(hero_, hero, hero_font, 0, hero_top + std::max(0, (hero_h - ui::line_height(hero_font)) / 2),
          hero_w, hero_h);
  }
};

void HomeConnect::loop() { if (!pictures.empty()) on_interval(millis()); }
void HomeConnect::on_interval(uint32_t now_ms) {
  if (pictures.empty()) return;
  const auto busy = tessera::squeeze(tessera::Work::BACKGROUND);
  for (auto *pic : pictures) pic->tick(now_ms, busy);
}

void HomeConnect::setup() { add_tile("appliance", [this]() { return new ApplianceTile(this); }); }
}  // namespace esphome::home_connect
