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
const char *device_key(Device d) {
  return d == Device::WASHER ? "washer" : d == Device::DISHWASHER ? "dishwasher" : "hob";
}
}  // namespace

// Both the grid and the native full-width card use these views. The card gets
// a separate drawing tree and receives live state through Tessera's tile index.
class View : public tessera::Tile {
 public:
  View(HomeConnect *plugin, Device device) : plugin_(plugin) { cfg_.device = device; }
  void create(const tessera::TileContext &c) final {
    tile_ = c.tile;
    snprintf(name_, sizeof(name_), "%s", c.name ? c.name : "");
    mount(c);
  }
  void expand(const tessera::CardContext &room, const Settings &settings) {
    cfg_ = settings;
    expanded_ = true;
    tessera::TileContext c{};
    c.parent=room.parent;
    c.width=room.width;
    c.height=room.height;
    c.columns=c.rows=2;
    mount(c);
  }
  void on_tap() final {
    if (expanded_) return;
    plugin_->detail = cfg_;
    tessera::open_card(plugin_->plugin_id(), "detail", "", tile_, title());
  }
 protected:
  virtual void mount(const tessera::TileContext &c) = 0;
  HomeConnect *plugin_;
  Settings cfg_;
  bool expanded_=false;
  int tile_=-1;
  char name_[129]{};
  const char *tr(const char *key) const { return plugin_->text(key); }
  const char *title() const { return *name_ ? name_ : tr(device_key(cfg_.device)); }
};

class ApplianceTile : public View {
 public:
  using View::View;
  ~ApplianceTile() override {
    if (!picture_.obj) return;
    auto &list = plugin_->pictures;
    list.erase(std::remove(list.begin(), list.end(), &picture_), list.end());
  }

  void mount(const tessera::TileContext &c) override {
    width_ = c.width;
    height_ = c.height;
    wide_ = c.columns >= 2 && c.rows == 1;
    detail_ = c.rows >= 2;
    std::string style = "illustration";
    if (!expanded_) {
      snprintf(cfg_.unit, sizeof(cfg_.unit), "%s", c.options["duration_unit"] | "auto");
      cfg_.program = c.options["show_program"] | true;
      cfg_.phase = c.options["show_phase"] | true;
      cfg_.progress = c.options["show_progress"] | true;
      cfg_.end = c.options["show_end"] | true;
      cfg_.warnings = c.options["show_warnings"] | true;
      cfg_.animate = c.options["animate"] | true;
      style = c.options["display_style"] | "illustration";
      finish_ = style == "finish";
    } else {
      for (auto &row : facts_) row = ui::label(c.parent, Font::BODY, theme::INK);
    }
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
    std::string unit = cfg_.unit;
    if (unit == "auto") unit = e["remaining"]["attributes"]["unit_of_measurement"] | "";
    seconds_ = remaining_seconds(value(e, "remaining"), normalize(unit));
    progress_ = progress_percent(value(e, "progress"));
    const std::string program = value(e, "program");
    const std::string phase = value(e, "phase");
    if (expanded_) {
      const bool wash = cfg_.device == Device::WASHER;
      const auto a = value(e,wash ? "detergent1" : "salt");
      const auto b = value(e,wash ? "detergent2" : "rinse_aid");
      full_[0] = a == "full";
      full_[1] = b == "full";
      closed_ = value(e,"door") == "closed" || value(e,"door") == "off";
      const auto temp = number(value(e,"temperature"));
      const auto rpm = number(value(e,"spin_speed"));
      const std::string unit_t = e["temperature"]["attributes"]["unit_of_measurement"] | "";
      temp_ = temp>0 && temp<=100 && unit_t=="°C" ? static_cast<int>(temp) : -1;
      rpm_ = rpm>0 && rpm<=3000 ? static_cast<int>(rpm) : -1;
    }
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
    cfg_.deadline.update(status_, open_, seconds_, tessera::epoch());
    paint(tessera::epoch());
  }

  void on_tick(uint32_t now) override {
    cfg_.deadline.update(status_, open_, seconds_, now);
    const bool end_visible = cfg_.end && now && cfg_.deadline.end > now;
    if (end_visible != last_end_visible_) paint(now);
  }
  void on_theme() override { paint(tessera::epoch()); }

 private:
  enum Warning : unsigned { ERROR=1, ATTENTION=2, SALT=4, RINSE=8, DOS1=16, DOS2=32, MESSAGE=64 };
  Illustration picture_;
  bool finish_=false, closed_=false, full_[2]{};
  int temp_=-1, rpm_=-1;
  lv_obj_t *facts_[3]{}, *marks_[3]{}, *stages_[3]{};
  int width_=0, height_=0;
  bool wide_=false, detail_=false, open_=false, last_end_visible_=false;
  Status status_=Status::UNKNOWN;
  int seconds_=-1, progress_=-1;
  unsigned warning_bits_=0;
  const char *program_key_="", *phase_key_="";
  lv_obj_t *icon_{}, *title_{}, *summary_{}, *hero_{}, *percentage_{}, *foot_{}, *extra_{}, *warning_{};
  lv_obj_t *track_{}, *fill_{}, *ring_{};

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
    if (!cfg_.warnings || !warning_bits_) return "";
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
    pic.motion = moving(status_, open_, pic.stage, cfg_.animate) && !(warning_bits_ & ERROR);
    int h = height_;
    const bool tall = detail_ && height_ > width_ && h >= 4*line + 2*gap;
    const bool exact = kind == Device::WASHER ? (pic.stage >= 0 && std::string(phase_key_) != "f_prewash")
        : (std::string(phase_key_) != "f_prerinse" && std::string(phase_key_) != "f_rinsing");
    const bool strip = exact && marks_[0] && cfg_.phase && pic.stage >= 0 && h >= 7*line + 5*gap;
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
    if (expanded_) {
      if (status_ != Status::UNKNOWN && h >= 5*line+5*gap) {
        const bool wash = kind == Device::WASHER;
        std::string facts[3];
        int n=0;
        if (wash && active(status_)) {
          if (temp_>0) facts[n++]=std::to_string(temp_)+" °C";
          if (rpm_>0) facts[n++]=std::to_string(rpm_)+" "+tr("rpm");
        }
        const char *keys[] = {wash ? "supply1" : "salinity",wash ? "supply2" : "rinse"};
        for (int j=0; j<2 && n<3; ++j)
          if (full_[j]) facts[n++]=std::string(tr(keys[j]))+" · "+tr("full");
        if (closed_ && n<3) facts[n++]=tr("door_closed");
        if (n>0) {
          const int cell = width_/n;
          int drawn=0;
          for (int j=0; j<n; ++j) {
            const int fw=ui::text_width(facts[j],Font::BODY);
            if (fw+gap>cell) continue;
            label(facts_[j],facts[j],Font::BODY,j*cell+(cell-fw)/2,h-line,fw,line);
            ++drawn;
          }
          if (drawn) h-=line+2*gap;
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
    const Device kind = cfg_.device;
    const std::string title = this->title();
    const bool running = active(status_);
    const bool timed = show_remaining(status_, open_, seconds_);
    const bool good = status_ == Status::FINISHED;
    const std::string warning = warning_text();
    if (!expanded_) ui::set_card_color(tessera::CardColor::NONE);
    ui::set_color(icon_, theme::INK);
    ui::set_color(hero_, theme::INK);
    ui::set_color(warning_, theme::INK);
    const auto progress_role = theme::ACCENT;
    const std::string state = tr(open_ && status_ != Status::UNKNOWN ? "door_open" : status_key(status_));
    std::string hero = timed ? left() : state;
    const std::string prog = (running && cfg_.program && *program_key_) ? tr(program_key_) : "";
    const std::string phase = (running && cfg_.phase && *phase_key_) ? tr(phase_key_) : "";
    last_end_visible_ = cfg_.end && now && cfg_.deadline.end > now;
    const std::string end = last_end_visible_
      ? tessera::fill(tr("end_at"), "time", tessera::clock_text(cfg_.deadline.end)) : "";
    const bool has_progress = cfg_.progress && !open_ && (timed || good) && (good || progress_ >= 0);
    const int p = good ? 100 : std::max(0, progress_);
    const std::string pct = has_progress ? std::to_string(p) + "%" : "";

    const int gap = std::max(2, ui::px(4));
    const int body_h = ui::line_height(Font::BODY);
    if (finish_ && last_end_visible_) hero = tessera::clock_text(cfg_.deadline.end);
    if (expanded_) for (auto *obj : facts_) visible(obj,false);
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
    if (wide_ && cfg_.end && !end.empty()) foot = joined(foot, secondary);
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

// A hob has its own sensor model. The same renderer handles a compact summary,
// a numbered list without a known layout, and a mapped four-zone plan.
class HobTile : public View {
 public:
  using View::View;

  void mount(const tessera::TileContext &c) override {
    w_=c.width;
    h_=c.height;
    if (!expanded_) {
      const char *connection = c.options["connection"] | "";
      cfg_.has_connection = *connection != 0;
      for (int i=0; i<4; ++i) {
        const std::string pos = c.options[key(i,'p')] | "unset";
        for (int p=0; p<4; ++p) if (pos == positions_[p]) cfg_.positions[i]=p;
      }
    }
    panel_=ui::block(c.parent,theme::INSTRUMENT);
    lv_obj_set_style_radius(panel_,ui::px(10),0);
    for (auto &obj : labels_) obj=ui::label(c.parent,Font::BODY,theme::INK);
    for (int i=0; i<4; ++i) {
      rings_[i]=ui::block(c.parent,theme::TRACK);
      lv_obj_set_style_radius(rings_[i],LV_RADIUS_CIRCLE,0);
      lv_obj_set_style_bg_opa(rings_[i],LV_OPA_TRANSP,0);
      lv_obj_set_style_border_width(rings_[i],std::max(2,ui::px(3)),0);
      digits_[i]=ui::label(c.parent,Font::TITLE,theme::INSTRUMENT_INK);
    }
    paint();
  }

  void on_state(JsonObjectConst data) override {
    JsonObjectConst e=data["entities"];
    hob_=Hob{};
    hob_.connection=binary_value(value(e,"connection"));
    // A configured but unavailable connection must not show stale zones.
    if (cfg_.has_connection && hob_.connection!=1) hob_.connection=0;
    if (hob_.connection!=0) {
      hob_.power=binary_value(value(e,"power"));
      hob_.lock=binary_value(value(e,"lock"));
      hob_.joined=binary_value(value(e,"joined"));
      for (int i=0; i<4; ++i) {
        auto &z=hob_.zones[i];
        z.state=zone_state(value(e,key(i,'s').c_str()));
        if (z.state==ZoneState::ACTIVE) {
          z.level=power_level(value(e,key(i,'l').c_str()));
          const auto timer=e[key(i,'m')];
          z.minutes=minutes_left(remaining_seconds(timer["state"] | "",
              normalize(timer["attributes"]["unit_of_measurement"] | "")));
        }
        if (z.state==ZoneState::ACTIVE || z.state==ZoneState::RESIDUAL_HEAT) {
          const auto temp=e[key(i,'t')];
          const double t=number(temp["state"] | "");
          const std::string unit=temp["attributes"]["unit_of_measurement"] | "";
          if (unit=="°C" && t>0 && t<=500) z.temperature=static_cast<int>(std::lround(t));
        }
      }
    }
    paint();
  }
  void on_theme() override { paint(); }
  void on_tick(uint32_t now) override {
    if (!mapped(cfg_.positions)) return;
    for (int i=0; i<4; ++i) {
      if (hob_.zones[i].state==ZoneState::ACTIVE)
        lv_obj_set_style_border_width(rings_[i],std::max(2,ui::px(now%2 ? 3 : 4)),0);
    }
  }

 private:
  Hob hob_;
  lv_obj_t *panel_{};
  int w_=0,h_=0;
  lv_obj_t *labels_[7]{}, *rings_[4]{}, *digits_[4]{};
  static constexpr const char *positions_[4]={"rl","rr","fl","fr"};
  // Compact keys keep all four groups below the serialized options budget.
  static std::string key(int i,char field) {
    return std::string(1,field)+std::to_string(i+1);
  }
  std::string reading(const Zone &z, bool compact) const {
    switch (z.state) {
      case ZoneState::RESIDUAL_HEAT: return compact ? "H" : tr("residual");
      case ZoneState::OFF: return compact ? "-" : tr("off");
      case ZoneState::BLOCKED: return compact ? "x" : tr("not_selectable");
      case ZoneState::UNKNOWN: return compact ? "?" : tr("unavailable");
      case ZoneState::ACTIVE: break;
    }
    if (z.level==-1) return compact ? "~" : tr("warm");
    if (z.level==-2) return compact ? "P" : tr("boost");
    if (z.level==-3) return compact ? "P+" : tr("boost2");
    if (!z.level) return compact ? "+" : tr("on");
    return std::to_string(z.level/10)+(z.level%10 ? tr("half_step") : "");
  }
  void paint() {
    const int line=ui::line_height(Font::BODY), gap=std::max(2,ui::px(4));
    for (auto *obj : labels_) visible(obj,false);
    for (int i=0; i<4; ++i) {
      visible(rings_[i],false);
      visible(digits_[i],false);
    }
    const bool plan=mapped(cfg_.positions) && hob_.connection!=0;
    const int side=plan ? std::min(h_,w_*44/100) : 0;
    const int diameter=(side-3*gap)/2;
    const bool plot=diameter>=2*line && w_-side-gap>=5*line;
    const int x=plot ? side+gap : 0, width=w_-x;
    visible(panel_,plot);
    if (plot) {
      box(panel_,0,(h_-side)/2,side,side);
      for (int i=0; i<4; ++i) {
        const auto &z=hob_.zones[i];
        const int pos=cfg_.positions[i];
        const int left=gap+(pos%2)*(diameter+gap);
        const int top=(h_-side)/2+gap+(pos/2)*(diameter+gap);
        const auto role=z.state==ZoneState::RESIDUAL_HEAT ? theme::MARK_AMBER :
                        z.state==ZoneState::ACTIVE ? theme::MARK_BLUE : theme::INSTRUMENT_LINE;
        auto *ring=rings_[i];
        box(ring,left,top,diameter,diameter);
        lv_obj_set_style_border_width(ring,std::max(2,ui::px(3)),0);
        lv_obj_set_style_border_color(ring,ui::color(role),0);
        visible(ring,true);
        const auto text=reading(z,true);
        const Font f=fitting(text,diameter-2*gap,diameter-2*gap,Font::HEADLINE);
        const int tw=ui::text_width(text,f), th=ui::line_height(f);
        if (tw+2*gap>diameter) continue;
        ui::set_font(digits_[i],f);
        ui::set_text(digits_[i],text);
        box(digits_[i],left+(diameter-tw)/2,top+(diameter-th)/2,tw,th);
        visible(digits_[i],true);
      }
    }
    int y=0;
    auto row = [&](int idx,const std::string &text,Font font) {
      const int height=ui::line_height(font);
      if (text.empty() || y+height>h_ || ui::text_width(text,font)>width) return false;
      auto *obj=labels_[idx];
      ui::set_font(obj,font);
      ui::set_text(obj,text);
      box(obj,x,y,width,height);
      visible(obj,true);
      y+=height+gap;
      return true;
    };
    if (!expanded_ && h_>=2*line+gap) {
      const std::string name=title();
      const auto f=fitting(name,width,h_-line-gap,Font::TITLE);
      ui::set_color(labels_[0],theme::MUTED);
      if (!row(0,name,f)) row(0,tr("hob"),Font::BODY);
    }
    const int hot=hob_.count(ZoneState::RESIDUAL_HEAT), active_n=hob_.count(ZoneState::ACTIVE);
    std::string summary=tr(hob_.summary());
    if (active_n) {
      const std::string count=std::string(tr("active_count"))+" "+std::to_string(active_n);
      summary=hot ? summary+" · "+count : count;
    }
    const int keep=expanded_ && h_>=5*line+4*gap ? 4*(line+gap) : 0;
    if (!row(1,summary,fitting(summary,width,h_-y-keep,Font::VALUE)) &&
        !row(1,tr(hob_.summary()),Font::BODY)) row(1,hot ? "H" : "?",Font::BODY);
    if (hob_.connection==0) return;
    // Show hot and active zones first when the list cannot fit all four.
    for (ZoneState state : {ZoneState::RESIDUAL_HEAT,ZoneState::ACTIVE,ZoneState::UNKNOWN,
                            ZoneState::BLOCKED,ZoneState::OFF}) {
      for (int i=0; i<4; ++i) {
        const auto &z=hob_.zones[i];
        if (z.state!=state || (!expanded_ && state!=ZoneState::RESIDUAL_HEAT && state!=ZoneState::ACTIVE)) continue;
        const std::string number=std::to_string((i+1)*100);
        const std::string name=plan ? std::string(tr(positions_[cfg_.positions[i]])) :
                                     std::string(tr("zone"))+" "+number;
        std::string text=name+" · "+reading(z,false);
        auto append = [&](const std::string &part) {
          if (ui::text_width(text+" · "+part,Font::BODY)<=width) text+=" · "+part;
        };
        if (z.minutes>0) append(tessera::format(tr("time_minutes"),z.minutes));
        if (z.temperature>0) append(std::to_string(z.temperature)+" °C");
        if (!row(i+2,text,Font::BODY)) row(i+2,number+" · "+reading(z,true),Font::BODY);
      }
    }
    if (expanded_) {
      std::string footer;
      auto add = [&](const char *k,int flag) {
        if (flag<0) return;
        const std::string next=footer+(footer.empty()?"":" · ")+tr(k)+" "+tr(flag?"on":"off");
        if (ui::text_width(next,Font::BODY)<=width) footer=next;
      };
      add("lock",hob_.lock);
      add("joined",hob_.joined);
      add("connection",hob_.connection);
      row(6,footer,Font::BODY);
    }
  }
};

class Detail : public tessera::Card {
 public:
  explicit Detail(HomeConnect *plugin) : plugin_(plugin) {}
  ~Detail() override { delete view_; }
  void open(const tessera::CardContext &room) override {
    const auto &cfg=plugin_->detail;
    if (cfg.device==Device::HOB) view_=new HobTile(plugin_,cfg.device);
    else view_=new ApplianceTile(plugin_,cfg.device);
    view_->expand(room,cfg);
  }
  void on_state(JsonObjectConst data) override { view_->on_state(data); }
  void on_theme() override { view_->on_theme(); }
  void on_tick(uint32_t now) override { view_->on_tick(now); }
 private:
  HomeConnect *plugin_;
  View *view_{};
};

void HomeConnect::loop() { if (!pictures.empty()) on_interval(millis()); }
void HomeConnect::on_interval(uint32_t now_ms) {
  if (pictures.empty()) return;
  const auto busy = tessera::squeeze(tessera::Work::BACKGROUND);
  for (auto *pic : pictures) pic->tick(now_ms, busy);
}

void HomeConnect::setup() {
  add_tile("washer", [this]() { return new ApplianceTile(this,Device::WASHER); });
  add_tile("dishwasher", [this]() { return new ApplianceTile(this,Device::DISHWASHER); });
  add_tile("hob", [this]() { return new HobTile(this,Device::HOB); });
  add_card("detail", [this]() { return new Detail(this); }, true);
}
}  // namespace esphome::home_connect
