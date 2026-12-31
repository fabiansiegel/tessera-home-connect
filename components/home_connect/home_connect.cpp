#include "home_connect.h"
#include "model.h"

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
  explicit ApplianceTile(const tessera::Plugin *plugin) : plugin_(plugin) {}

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

    if (detail_) {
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
  const tessera::Plugin *plugin_;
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
  void paint(uint32_t now) {
    if (!hero_) return;
    const Device kind = fixed_ == Device::UNKNOWN ? detected_ : fixed_;
    const std::string title = *name_ ? name_ : tr(kind == Device::WASHER ? "washer" : kind == Device::DISHWASHER ? "dishwasher" : "appliance");
    const bool running = active(status_);
    const bool timed = show_remaining(status_, open_, seconds_);
    const bool good = status_ == Status::FINISHED;
    const bool error = status_ == Status::ERROR || (warnings_on_ && (warning_bits_ & ERROR));
    const std::string warning = warning_text();
    const bool tinted = error || !warning.empty() || good;
    ui::set_card_color(error ? tessera::CardColor::RED : !warning.empty() ? tessera::CardColor::ORANGE :
                      good ? tessera::CardColor::GREEN : tessera::CardColor::NONE);
    // Let the card carry the status hue. Use the theme's foreground text
    // colour rather than repeating orange/green ink on the tinted ground.
    ui::set_color(icon_, theme::INK);
    ui::set_color(hero_, theme::INK);
    ui::set_color(warning_, theme::INK);
    // Progress is a reading, not another warning. Keep it legible in both
    // themes, using the normal accent only on a neutral card.
    const auto progress_role = tinted ? theme::INK : theme::ACCENT;
    const std::string state = tr(open_ && status_ != Status::UNKNOWN ? "door_open" : status_key(status_));
    const std::string hero = timed ? left() : state;
    const std::string prog = (running && program_on_ && *program_key_) ? tr(program_key_) : "";
    const std::string phase = (running && phase_on_ && *phase_key_) ? tr(phase_key_) : "";
    last_end_visible_ = end_on_ && now && deadline_.end > now;
    const std::string end = last_end_visible_
      ? tessera::fill(tr("end_at"), "time", tessera::clock_text(deadline_.end)) : "";
    const bool has_progress = progress_on_ && (timed || good) && (good || progress_ >= 0);
    const int p = good ? 100 : std::max(0, progress_);
    const std::string pct = has_progress ? std::to_string(p) + "%" : "";

    const int gap = std::max(2, ui::px(4));
    const int body_h = ui::line_height(Font::BODY);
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
    const std::string compact_info = (!timed || status_ != Status::RUNNING) ? (timed ? state : "") :
        (!side && !sub.empty() ? sub : "");
    std::string foot = detail_ ? joined(prog, phase) : compact_info;
    const std::string detail_context = timed && status_ != Status::RUNNING ? state : end;
    if (wide_ && end_on_ && !end.empty()) foot = joined(foot, end);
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
    const bool use_ring = detail_ && ring_ && has_progress && ring_size >= 2 * body_h + gap;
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

void HomeConnect::setup() { add_tile("appliance", [this]() { return new ApplianceTile(this); }); }
}  // namespace esphome::home_connect
