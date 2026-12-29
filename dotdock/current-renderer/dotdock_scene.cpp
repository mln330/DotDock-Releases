#include "wisp/shell/dotdock_scene.hpp"
#include "wisp/shell/dotdock_palette.hpp"

#include <algorithm>
#include <cmath>
#include <set>

#include "wisp/base/json.hpp"
#include "wisp/ui/fonts.hpp"
namespace wisp::shell::dotdock {
namespace {
std::string str(const Value& v, const char* k) {
    auto* p = v.find(k);
    return p && p->type() == Value::Type::String ? p->as_string() : "";
}
int num(const Value& v, const char* k) {
    auto* p = v.find(k);
    return p && p->type() == Value::Type::Int
               ? (p->as_int() >= 0 && p->as_int() <= 100000 ? int(p->as_int()) : -1)
               : -1;
}
// Chart line bounds are intentionally signed and integral. Unlike the legacy
// chart/bar helper, negative values are meaningful when within an explicit range.
constexpr int chart_limit=100000;
bool signed_chart_value(const Value* v,int& out) {
    if(!v||v->type()!=Value::Type::Int||v->as_int() < -chart_limit||v->as_int() > chart_limit)return false;
    out=static_cast<int>(v->as_int()); return true;
}
bool safe(std::string_view s, size_t max = 256) {
    if (s.empty() || s.size() > max || s.find("://") != s.npos || s.find("javascript:") != s.npos)
        return false;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = s[i];
        if (c < 32 || c == 127) return false;
        if (c < 128) {
            ++i;
            continue;
        }
        size_t bad = 0, n = json_detail::utf8_sequence(s, i, &bad);
        if (!n) return false;
        i += n;
    }
    return true;
}
bool id(std::string_view s) {
    return safe(s, 48) && std::all_of(s.begin(), s.end(), [](unsigned char c) {
               return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
           });
}
bool keys(const Value& v, std::initializer_list<const char*> allowed) {
    if (v.type() != Value::Type::Map) return false;
    for (const auto& [k, _] : v.as_map()) {
        bool ok = false;
        for (auto* a : allowed) ok |= k == a;
        if (!ok) return false;
    }
    return true;
}
bool rich_text(std::string_view s, size_t max) {
    if (!safe(s, max) || s.find_first_of("<>@") != s.npos) return false;
    std::string ascii(s);
    std::transform(ascii.begin(), ascii.end(), ascii.begin(), [](unsigned char c) { return static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c); });
    if (ascii.find("javascript:") != ascii.npos || ascii.find("data:") != ascii.npos ||
        ascii.find("file:") != ascii.npos || ascii.find("mailto:") != ascii.npos || ascii.find("www.") != ascii.npos) return false;
    for (size_t i=0;i+2<s.size();++i) {
        auto a=static_cast<unsigned char>(s[i]), b=static_cast<unsigned char>(s[i+1]), c=static_cast<unsigned char>(s[i+2]);
        if ((a==0xE2 && ((b==0x80 && ((c>=0x8B&&c<=0x8F)||(c>=0xAA&&c<=0xAE))) || (b==0x81&&c>=0xA0&&c<=0xAF))) ||
            (a==0xEF&&b==0xBB&&c==0xBF)) return false;
    }
    return true;
}
// Match the relay's Cc/Cf and URL-like text checks for the new line style.
// Keep the legacy bar validator untouched; historical bar payloads retain behavior.
bool line_text(std::string_view s,size_t max) {
    if(!safe(s,max)||s.find_first_of("<>@")!=s.npos)return false;
    std::string lower(s);
    std::transform(lower.begin(),lower.end(),lower.begin(),[](unsigned char c){return static_cast<char>(c>='A'&&c<='Z'?c+32:c);});
    for(const char* x:{"javascript:","data:","file:","mailto:","tel:","www."})if(lower.find(x)!=lower.npos)return false;
    constexpr uint32_t hidden[][2]={{0x0,0x1f},{0x7f,0x9f},{0xad,0xad},{0x600,0x605},{0x61c,0x61c},{0x6dd,0x6dd},{0x70f,0x70f},{0x890,0x891},{0x8e2,0x8e2},{0x180e,0x180e},{0x200b,0x200f},{0x202a,0x202e},{0x2060,0x2064},{0x2066,0x206f},{0xfeff,0xfeff},{0xfff9,0xfffb},{0x110bd,0x110bd},{0x110cd,0x110cd},{0x13430,0x1343f},{0x1bca0,0x1bca3},{0x1d173,0x1d17a},{0xe0001,0xe0001},{0xe0020,0xe007f}};
    for(size_t i=0;i<s.size();){
        unsigned char lead=s[i];size_t bad=0,n=lead<128?1:json_detail::utf8_sequence(s,i,&bad);
        if(!n)return false;
        uint32_t cp=lead&(n==1?0x7f:n==2?0x1f:n==3?0x0f:0x07);
        for(size_t j=1;j<n;++j)cp=(cp<<6)|(static_cast<unsigned char>(s[i+j])&0x3f);
        for(const auto& r:hidden)if(cp>=r[0]&&cp<=r[1])return false;
        i+=n;
    }
    return true;
}
bool icon_ok(std::string_view icon) {
    return icon == "sun" || icon == "partly" || icon == "cloud" || icon == "rain" ||
           icon == "snow" || icon == "storm" || icon == "fog" || icon == "mixed" ||
           icon == "unknown" || icon == "check" || icon == "clock" || icon == "material" ||
           icon == "queue" || icon == "power";
}
struct Validator {
    unsigned count = 0, bytes = 0, line_charts = 0;
    std::set<std::string> ids, statuses;
    std::vector<std::string> targets;
    bool node(const Value& v, unsigned depth) {
        if (depth > 4 || ++count > 32) return false;
        const auto type = str(v, "type"), name = str(v, "id");
        if (!id(name) || !ids.insert(name).second) return false;
        if (type == "column" || type == "grid" || type == "card" || type == "list" || type == "rows" || type == "pairs") {
            if (!keys(v, {"type", "id", "children"})) return false;
            auto* c = v.find("children");
            if (!c || c->type() != Value::Type::List || c->as_list().empty() ||
                c->as_list().size() > 8)
                return false;
            for (const auto& x : c->as_list())
                if ((type == "rows" && str(x, "type") != "row") || (type == "pairs" && str(x,"type")!="pair") || !node(x, depth + 1)) return false;
            return true;
        }
        if (type == "pair") {
            return keys(v,{"type","id","first_label","first_value","second_label","second_value","tag"}) &&
                   (!v.find("tag")||rich_text(str(v,"tag"),48)) &&
                   rich_text(str(v,"first_label"),48) && rich_text(str(v,"second_label"),48) &&
                   rich_text(str(v,"first_value"),16) && rich_text(str(v,"second_value"),16);
        }
        if (type == "hero" || type == "row") {
            if (!icon_ok(str(v, "icon")) || !rich_text(str(v, "text"), type == "hero" ? 64 : 30) ||
                !rich_text(str(v, "value"), 24)) return false;
            if (type == "hero") return keys(v, {"type", "id", "icon", "text", "value", "detail"}) &&
                rich_text(str(v, "detail"), 64);
            return keys(v, {"type", "id", "icon", "text", "value", "secondary"}) &&
                rich_text(str(v, "secondary"), 24);
        }
        if (type == "progress")
            return keys(v, {"type", "id", "text", "value", "maximum"}) &&
                   safe(str(v, "text"), 64) && num(v, "maximum") > 0 && num(v, "maximum") <= 1000 &&
                   num(v, "value") >= 0 && num(v, "value") <= num(v, "maximum");
        if (type == "chart") {
            if (!keys(v, {"type", "id", "text", "points", "style", "min", "max"}))return false;
            const bool explicit_style=v.find("style")!=nullptr;
            const auto style=explicit_style?str(v,"style"):"bar";
            if(style!="bar"&&style!="line")return false;
            const bool line=style=="line";
            if(line&&++line_charts>8)return false;
            if(!(line?line_text(str(v,"text"),64):safe(str(v,"text"),64)))return false;
            auto* p=v.find("points");
            if(!p||p->type()!=Value::Type::List||p->as_list().size()<(line?2u:1u)||p->as_list().size()>8)return false;
            const auto lo=v.find("min"),hi=v.find("max");
            int min=0,max=100;
            if(lo||hi){
                if(!line||!signed_chart_value(lo,min)||!signed_chart_value(hi,max)||min>=max)return false;
            }
            for(const auto& x:p->as_list()){
                if(!keys(x,{"label","value"})||!(line?line_text(str(x,"label"),32):safe(str(x,"label"),32)))return false;
                int value;
                if(!signed_chart_value(x.find("value"),value)||value<min||value>max)return false;
            }
            return true;
        }
        if (!safe(str(v, "text"))) return false;
        bytes += str(v, "text").size();
        if (bytes > 2048) return false;
        if (type == "text" || type == "heading") return keys(v, {"type", "id", "text"});
        if (type == "metric")
            return keys(v, {"type", "id", "text", "value"}) && safe(str(v, "value"), 32);
        if (type == "status") {
            statuses.insert(name);
            return keys(v, {"type", "id", "text"});
        }
        if (type == "button" && str(v, "action") == "toggle-details") {
            if (!keys(v, {"type", "id", "text", "action", "children"})) return false;
            const auto* details = v.find("children");
            if (!details || details->type() != Value::Type::List || details->as_list().empty() ||
                details->as_list().size() > 8)
                return false;
            for (const auto& child : details->as_list())
                if (!node(child, depth + 1)) return false;
            return true;
        }
        if (type == "button") {
            if (!keys(v, {"type", "id", "text", "action", "target"}) ||
                str(v, "action") != "toggle" || !id(str(v, "target")))
                return false;
            targets.push_back(str(v, "target"));
            return true;
        }
        return false;
    }
};
// Adapt the public ViewSpec vocabulary to the same bounded internal tree.
Value normalize(const Value& v, unsigned& next, unsigned depth, bool& ok, bool rich) {
    if (depth > 4 || next >= 32) {
        ok = false;
        return {};
    }
    const std::string kind = str(v, "type"), name = "node-" + std::to_string(++next);
    Map out{{"type", kind}, {"id", name}};
    auto bad = [&]() {
        ok = false;
        return Value{};
    };
    if (kind == "pair") {
        if (!rich || !keys(v,{"type","first_label","first_value","second_label","second_value","tag"}))return bad();
        out["first_label"]=str(v,"first_label");out["first_value"]=str(v,"first_value");
        out["second_label"]=str(v,"second_label");out["second_value"]=str(v,"second_value");if(v.find("tag"))out["tag"]=str(v,"tag");
    } else if (kind == "hero" || kind == "row") {
        if (!rich) return bad();
        if (!keys(v, kind == "hero" ? std::initializer_list<const char*>{"type", "icon", "label", "value", "detail"}
                                     : std::initializer_list<const char*>{"type", "icon", "label", "primary", "secondary"})) return bad();
        out["icon"] = str(v, "icon");
        out["text"] = str(v, "label");
        out["value"] = str(v, kind == "hero" ? "value" : "primary");
        out[kind == "hero" ? "detail" : "secondary"] = str(v, kind == "hero" ? "detail" : "secondary");
    } else if (kind == "rows" || kind == "pairs") {
        if (!rich) return bad();
        if (!keys(v, {"type", "children"})) return bad();
        auto* c = v.find("children");
        if (!c || c->type() != Value::Type::List || c->as_list().empty() || c->as_list().size() > 8) return bad();
        List children;
        for (const auto& child : c->as_list()) {
            if (str(child, "type") != (kind=="rows"?"row":"pair")) return bad();
            children.push_back(normalize(child, next, depth + 1, ok, rich));
        }
        out["children"] = std::move(children);
    } else if (kind == "grid" || kind == "card") {
        if (!keys(v, kind == "grid"
                         ? std::initializer_list<const char*>{"type", "columns", "children"}
                         : std::initializer_list<const char*>{"type", "title", "children"}))
            return bad();
        auto* c = v.find("children");
        if (!c || c->type() != Value::Type::List || c->as_list().empty() || c->as_list().size() > 8)
            return bad();
        if (kind == "grid" && (num(v, "columns") < 1 || num(v, "columns") > 2)) return bad();
        if (kind == "grid" && num(v, "columns") == 1) out["type"] = "column";
        List children;
        if (kind == "card" && v.find("title")) {
            if (!safe(str(v, "title"), 48)) return bad();
            children.emplace_back(Map{{"type", "heading"},
                                      {"id", "node-" + std::to_string(++next)},
                                      {"text", str(v, "title")}});
        }
        for (const auto& child : c->as_list())
            children.push_back(normalize(child, next, depth + 1, ok, rich));
        out["children"] = std::move(children);
    } else if (kind == "heading" || kind == "text") {
        if (!keys(v, {"type", "text"})) return bad();
        out["text"] = str(v, "text");
    } else if (kind == "metric") {
        if (!keys(v, {"type", "label", "value", "unit"})) return bad();
        auto* value = v.find("value");
        if (!value) return bad();
        std::string number;
        if (value->type() == Value::Type::String)
            number = value->as_string();
        else if ((value->type() == Value::Type::Int || value->type() == Value::Type::Double) &&
                 std::isfinite(value->as_double()) && std::abs(value->as_double()) <= 1e9)
            number = to_json(*value);
        if (!safe(number, 32)) return bad();
        if (v.find("unit")) {
            if (!safe(str(v, "unit"), 12)) return bad();
            number += " " + str(v, "unit");
        }
        out["text"] = str(v, "label");
        out["value"] = number;
    } else if (kind == "progress") {
        if (!keys(v, {"type", "label", "value", "max"})) return bad();
        out["text"] = str(v, "label");
        out["value"] = num(v, "value");
        out["maximum"] = num(v, "max");
    } else if (kind == "chart") {
        if (!keys(v, {"type", "label", "points", "style", "min", "max"})) return bad();
        out["text"] = str(v, "label");
        for(const auto* k:{"style","min","max"})if(auto* field=v.find(k))out[k]=*field;
        auto* points = v.find("points");
        if (!points || points->type() != Value::Type::List || points->as_list().size()>8) return bad();
        List values;
        unsigned n=0,ordinal=0;
        const bool line=str(v,"style")=="line";
        for (const auto& point : points->as_list()) {
            ++ordinal;
            if (point.type() == Value::Type::Int)
                values.emplace_back(Map{{"label", std::to_string(line?ordinal:++n)}, {"value", point}});
            else
                values.push_back(point);
        }
        out["points"] = std::move(values);
    } else if (kind == "list") {
        if (!keys(v, {"type", "items"})) return bad();
        auto* items = v.find("items");
        if (!items || items->type() != Value::Type::List || items->as_list().size() > 8 ||
            items->as_list().empty())
            return bad();
        List children;
        for (const auto& item : items->as_list()) {
            if (item.type() != Value::Type::String) return bad();
            children.emplace_back(
                Map{{"type", "text"}, {"id", "node-" + std::to_string(++next)}, {"text", item}});
        }
        out["children"] = std::move(children);
    } else if (kind == "button") {
        if (!keys(v, {"type", "label", "action", "details"}) ||
            str(v, "action") != "toggle-details")
            return bad();
        const auto* details = v.find("details");
        if (!details || details->type() != Value::Type::List || details->as_list().empty() ||
            details->as_list().size() > 8)
            return bad();
        List children;
        for (const auto& child : details->as_list())
            children.push_back(normalize(child, next, depth + 1, ok, rich));
        out["text"] = str(v, "label");
        out["action"] = "toggle-details";
        out["children"] = std::move(children);
    } else
        return bad();
    return Value(std::move(out));
}
lv_obj_t* container(lv_obj_t* p, bool card = false) {
    auto* o = lv_obj_create(p);
    lv_obj_remove_style_all(o);
    lv_obj_set_width(o, LV_PCT(100));
    lv_obj_set_height(o, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(o, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(o, 8, 0);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    if (card) {
        lv_obj_set_style_bg_color(o, wisp::shell::aurora::rgb(0x202B2E), 0);
        lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(o, 16, 0);
        if(wisp::shell::aurora::light){lv_obj_set_style_border_width(o,1,0);lv_obj_set_style_border_color(o,lv_color_hex(wisp::shell::aurora::outline(0x202B2E)),0);lv_obj_set_style_border_post(o,true,0);}
        lv_obj_set_style_pad_all(o, 12, 0);
    }
    return o;
}
lv_obj_t* text(lv_obj_t* p, const std::string& s, bool large = false, uint32_t colour = 0xF1F3EF) {
    auto* o = lv_label_create(p);
    lv_obj_set_width(o, LV_PCT(100));
    lv_obj_set_style_text_font(o, wisp::shell::aurora::font(large?24:16), 0);
    lv_obj_set_style_text_color(o, wisp::shell::aurora::rgb(colour), 0);
    lv_label_set_long_mode(o, LV_LABEL_LONG_WRAP);
    lv_label_set_text(o, s.c_str());
    return o;
}
// Fixed semantic icons: local LVGL shapes only; no paths, code, image URL, or arbitrary glyph from a view.
lv_obj_t* icon(lv_obj_t* p, std::string_view name, int size) {
    auto* canvas = lv_obj_create(p);
    lv_obj_remove_style_all(canvas);
    lv_obj_set_size(canvas, size, size);
    lv_obj_remove_flag(canvas, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));
    auto shape = [&](int x, int y, int w, int h, uint32_t colour, int r = 2) {
        auto* o = lv_obj_create(canvas);
        lv_obj_remove_style_all(o);
        lv_obj_set_pos(o, x * size / 32, y * size / 32);
        lv_obj_set_size(o, std::max(1, w * size / 32), std::max(1, h * size / 32));
        lv_obj_set_style_bg_color(o, wisp::shell::aurora::rgb(colour), 0);
        lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(o, std::max(1, r * size / 32), 0);
        lv_obj_remove_flag(o, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));
        return o;
    };
    constexpr uint32_t gold = 0xE9B470, pale = 0xCED9D8, teal = 0x73BDB1, blue = 0x8DBFCB;
    auto sun = [&] { shape(10,10,12,12,gold,7); shape(15,2,2,5,gold); shape(15,25,2,5,gold);
        shape(2,15,5,2,gold); shape(25,15,5,2,gold); shape(5,5,3,3,gold); shape(24,5,3,3,gold);
        shape(5,24,3,3,gold); shape(24,24,3,3,gold); };
    auto cloud = [&](int y) { shape(4,y+8,24,10,pale,6); shape(7,y+3,11,13,pale,7); shape(14,y,13,15,pale,8); };
    if (name == "sun") sun();
    else if (name == "partly") { sun(); cloud(10); }
    else if (name == "cloud") cloud(6);
    else if (name == "rain" || name == "mixed" || name == "storm" || name == "snow") {
        cloud(1);
        if (name == "snow" || name == "mixed") { shape(6,22,5,5,pale,3); shape(23,22,5,5,pale,3); if(name=="snow") shape(14,26,5,5,pale,3); }
        if (name == "rain") { shape(8,22,3,7,blue); shape(15,24,3,7,blue); shape(22,21,3,7,blue); }
        if (name == "mixed") shape(15,23,3,8,blue);
        if (name == "storm") { shape(16,17,5,7,gold); shape(12,22,9,4,gold); shape(11,25,4,6,gold); }
    } else if (name == "fog") { shape(5,8,22,3,pale); shape(2,15,28,3,pale); shape(7,22,18,3,pale); }
    else if (name == "clock") { shape(3,3,26,26,teal,14); shape(6,6,20,20,0x202B2E,10); shape(15,8,3,10,pale); shape(16,15,8,3,pale); }
    else if (name == "material") { shape(4,5,24,22,teal,8); shape(10,10,12,12,0x202B2E,7); shape(14,14,4,4,pale,3); }
    else if (name == "queue") { shape(4,6,24,5,teal); shape(4,14,18,5,teal); shape(4,22,12,5,teal); }
    else if (name == "power") { shape(13,3,6,16,gold); shape(8,13,16,6,gold); shape(10,17,6,12,gold); }
    else if (name == "check") { shape(4,4,24,24,teal,13); auto* l = lv_label_create(canvas); lv_label_set_text(l, LV_SYMBOL_OK); lv_obj_set_style_text_color(l,wisp::shell::aurora::rgb(0x122528),0); lv_obj_set_style_text_font(l,ui::default_font(),0); lv_obj_center(l); }
    else { shape(5,5,22,22,blue,12); shape(14,10,4,10,0x202B2E); shape(14,23,4,4,0x202B2E,3); }
    return canvas;
}
// Width measured using the same fixed 16px font and spacing as the label.
int row_text_width(const std::string& text) {
    lv_point_t size{};
    lv_text_get_size(&size,text.c_str(),ui::default_font(),0,0,LV_COORD_MAX,LV_TEXT_FLAG_NONE);
    return size.x+2;  // small drawing/rounding margin
}
lv_obj_t* row_label(lv_obj_t* p,const std::string& s,int width,uint32_t colour,bool right=false) {
    auto* label=lv_label_create(p);
    lv_obj_set_width(label,width);lv_obj_set_height(label,LV_SIZE_CONTENT);
    lv_obj_set_style_pad_all(label,0,0);
    lv_obj_set_style_text_font(label,ui::default_font(),0);
    lv_obj_set_style_text_letter_space(label,0,0);
    lv_obj_set_style_text_line_space(label,0,0);
    lv_obj_set_style_text_color(label,wisp::shell::aurora::rgb(colour),0);
    lv_label_set_long_mode(label,LV_LABEL_LONG_WRAP);
    if(right)lv_obj_set_style_text_align(label,LV_TEXT_ALIGN_RIGHT,0);
    lv_label_set_text(label,s.c_str());return label;
}
void render_row(lv_obj_t* o,const Value& v) {
    const auto title=str(v,"text"),primary=str(v,"value"),secondary=str(v,"secondary");
    constexpr int icon_width=24,gap=5;
    constexpr uint32_t main=0xF1F3EF,muted=0xA2B4B3;
    lv_obj_set_style_pad_left(o,4,0);lv_obj_set_style_pad_right(o,4,0);
    lv_obj_set_style_border_width(o,1,0);lv_obj_set_style_border_side(o,LV_BORDER_SIDE_BOTTOM,0);
    lv_obj_set_style_border_color(o,wisp::shell::aurora::rgb(0x334447),0);
    // Resolve the actual parent/card/grid width, not a fixed display assumption.
    lv_obj_update_layout(o);
    const int available=lv_obj_get_content_width(o);
    const int label_width=row_text_width(title);
    const int primary_width=std::max(55,row_text_width(primary));
    const int secondary_width=std::max(53,row_text_width(secondary));
    if(available>=icon_width+3*gap+label_width+primary_width+secondary_width){
        // Preserve existing 29px density and traditional right-aligned value columns.
        lv_obj_set_flex_flow(o,LV_FLEX_FLOW_ROW);lv_obj_set_height(o,29);
        lv_obj_set_flex_align(o,LV_FLEX_ALIGN_START,LV_FLEX_ALIGN_CENTER,LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(o,gap,0);
        icon(o,str(v,"icon"),icon_width);
        auto* label=row_label(o,title,label_width,main);lv_obj_set_flex_grow(label,1);
        row_label(o,primary,primary_width,main,true);
        row_label(o,secondary,secondary_width,muted,true);
        return;
    }
    // Responsive fallback: title with its icon, then a second value line if
    // both fit; otherwise independent full-width wrapping labels. No ellipsis.
    lv_obj_set_flex_flow(o,LV_FLEX_FLOW_COLUMN);lv_obj_set_height(o,LV_SIZE_CONTENT);
    lv_obj_set_style_pad_top(o,3,0);lv_obj_set_style_pad_bottom(o,4,0);
    lv_obj_set_style_pad_row(o,2,0);
    auto* header=container(o);
    lv_obj_set_style_pad_column(header,gap,0);lv_obj_set_style_pad_row(header,2,0);
    if(available>=icon_width+gap+28){
        lv_obj_set_flex_flow(header,LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(header,LV_FLEX_ALIGN_START,LV_FLEX_ALIGN_CENTER,LV_FLEX_ALIGN_CENTER);
        icon(header,str(v,"icon"),icon_width);
        auto* label=row_label(header,title,std::max(1,available-icon_width-gap),main);
        lv_obj_set_flex_grow(label,1);
    }else{
        if(available>=icon_width)icon(header,str(v,"icon"),icon_width);
        row_label(header,title,LV_PCT(100),main);
    }
    const int pw=row_text_width(primary),sw=row_text_width(secondary);
    if(available>=pw+gap+sw){
        auto* values=container(o);lv_obj_set_flex_flow(values,LV_FLEX_FLOW_ROW);
        lv_obj_set_style_pad_column(values,gap,0);
        auto* first=row_label(values,primary,pw,main);lv_obj_set_flex_grow(first,1);
        row_label(values,secondary,sw,muted,true);
    }else{
        row_label(o,primary,LV_PCT(100),main);
        row_label(o,secondary,LV_PCT(100),muted);
    }
}
void bar(lv_obj_t* p, int percent) {
    auto* o = lv_bar_create(p);
    lv_obj_set_width(o, LV_PCT(100));
    lv_obj_set_height(o, 7);
    lv_bar_set_range(o, 0, 100);
    lv_bar_set_value(o, percent, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(o, wisp::shell::aurora::rgb(0x344447), LV_PART_MAIN);
    lv_obj_set_style_bg_color(o, wisp::shell::aurora::rgb(0x73BDB1), LV_PART_INDICATOR);
}
// A native LVGL chart series with bounded allocation and no animation/callbacks.
void line_chart(lv_obj_t* o,const Value& chart_spec) {
    int min=0,max=100;
    if(chart_spec.find("min"))signed_chart_value(chart_spec.find("min"),min);
    if(chart_spec.find("max"))signed_chart_value(chart_spec.find("max"),max);
    const auto& points=chart_spec.find("points")->as_list();
    constexpr uint32_t graph=0x122528,grid=0x344447,accent=0x73BDB1,muted=0xA2B4B3;
    text(o,str(chart_spec,"text"),true);
    text(o,"Y: "+std::to_string(min)+" to "+std::to_string(max),false,muted);

    auto* c=lv_chart_create(o);
    lv_obj_remove_style_all(c);
    lv_obj_set_size(c,LV_PCT(100),108);
    lv_obj_remove_flag(c,static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLLABLE|LV_OBJ_FLAG_CLICKABLE));
    lv_obj_set_style_bg_color(c,wisp::shell::aurora::rgb(graph),LV_PART_MAIN);
    lv_obj_set_style_bg_opa(c,LV_OPA_COVER,LV_PART_MAIN);
    lv_obj_set_style_radius(c,8,LV_PART_MAIN);
    lv_obj_set_style_pad_all(c,5,LV_PART_MAIN);
    lv_obj_set_style_border_width(c,1,LV_PART_MAIN);
    lv_obj_set_style_border_color(c,wisp::shell::aurora::rgb(grid),LV_PART_MAIN);
    lv_obj_set_style_border_opa(c,LV_OPA_COVER,LV_PART_MAIN);
    lv_obj_set_style_line_width(c,1,LV_PART_MAIN);
    lv_obj_set_style_line_color(c,wisp::shell::aurora::rgb(grid),LV_PART_MAIN);
    lv_obj_set_style_line_opa(c,LV_OPA_COVER,LV_PART_MAIN);
    lv_obj_set_style_line_width(c,2,LV_PART_ITEMS);
    lv_obj_set_style_line_opa(c,LV_OPA_COVER,LV_PART_ITEMS);
    lv_obj_set_style_line_rounded(c,true,LV_PART_ITEMS);
    lv_obj_set_style_size(c,6,6,LV_PART_INDICATOR);
    lv_obj_set_style_radius(c,LV_RADIUS_CIRCLE,LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(c,LV_OPA_COVER,LV_PART_INDICATOR);
    lv_chart_set_type(c,LV_CHART_TYPE_LINE);
    lv_chart_set_point_count(c,points.size());
    lv_chart_set_axis_range(c,LV_CHART_AXIS_PRIMARY_Y,min,max);
    lv_chart_set_div_line_count(c,3,0);
    auto* series=lv_chart_add_series(c,wisp::shell::aurora::rgb(accent),LV_CHART_AXIS_PRIMARY_Y);
    // LVGL owns its point array. Local data are copied into the series by index.
    for(unsigned i=0;i<points.size();++i){
        int value=0;signed_chart_value(points[i].find("value"),value);
        lv_chart_set_series_value_by_id(c,series,i,value);
    }
    lv_chart_refresh(c);
    // Endpoint labels and exact values below the plot, with compact wrapping.
    // Input order is the equally spaced X-axis; no inferred timestamps or units.
    auto* ends=container(o);
    lv_obj_set_flex_flow(ends,LV_FLEX_FLOW_ROW);lv_obj_set_style_pad_column(ends,4,0);
    auto* first=text(ends,str(points.front(),"label"),false,muted);lv_obj_set_width(first,LV_PCT(48));lv_obj_set_flex_grow(first,1);
    auto* last=text(ends,str(points.back(),"label"),false,muted);lv_obj_set_width(last,LV_PCT(48));lv_obj_set_flex_grow(last,1);lv_obj_set_style_text_align(last,LV_TEXT_ALIGN_RIGHT,0);
    std::string detail="Values (left to right)";
    for(const auto& point:points){
        int value=0;signed_chart_value(point.find("value"),value);
        detail+="\n"+str(point,"label")+": "+std::to_string(value);
    }
    auto* label=text(o,detail,false,muted);lv_obj_set_height(label,LV_SIZE_CONTENT);
}
}  // namespace
Result<Value> validate_scene(std::string_view json) {
    if (json.size() > 8192) return Result<Value>::err(ErrorCode::QuotaExceeded, "scene too large");
    if (!calc_unique_json_keys(json)) return Result<Value>::err(ErrorCode::InvalidArgument,"duplicate or invalid JSON member");
    auto v = from_json(json, 14);
    if (!v) return Result<Value>::err(ErrorCode::InvalidArgument, "invalid scene JSON");
    if (num(v.value(), "version") == 3) {
        CalcModel candidate;
        if (!candidate.load(v.value()))
            return Result<Value>::err(ErrorCode::InvalidArgument,"invalid local calculator ViewSpec");
        return v;
    }
    if (!v.value().find("nodes"))
        return Result<Value>::err(ErrorCode::InvalidArgument, "ViewSpec nodes required");
    if (v.value().find("nodes")) {
        if (!keys(v.value(), {"version", "view_id", "title", "nodes"}) ||
            !id(str(v.value(), "view_id")) || (num(v.value(), "version") != 1 && num(v.value(), "version") != 2))
            return Result<Value>::err(ErrorCode::InvalidArgument, "invalid ViewSpec envelope");
        auto* nodes = v.value().find("nodes");
        if (!nodes || nodes->type() != Value::Type::List || nodes->as_list().empty() ||
            nodes->as_list().size() > 8)
            return Result<Value>::err(ErrorCode::InvalidArgument, "invalid nodes");
        unsigned next = 0;
        bool ok = true;
        List children;
        for (const auto& node : nodes->as_list()) children.push_back(normalize(node, next, 1, ok, num(v.value(), "version") == 2));
        if (!ok) return Result<Value>::err(ErrorCode::InvalidArgument, "unsupported ViewSpec node");
        v = Result<Value>::ok(Value(Map{
            {"version", 1},
            {"title", str(v.value(), "title")},
            {"root",
             Value(Map{{"type", "column"}, {"id", "root"}, {"children", std::move(children)}})}}));
    }
    Validator validator;
    auto* root = v.value().find("root");
    if (!keys(v.value(), {"version", "title", "root"}) || num(v.value(), "version") != 1 ||
        !safe(str(v.value(), "title"), 48) || !root || !validator.node(*root, 0))
        return Result<Value>::err(ErrorCode::InvalidArgument, "unsupported declarative scene");
    for (const auto& target : validator.targets)
        if (!validator.statuses.contains(target))
            return Result<Value>::err(ErrorCode::InvalidArgument, "invalid local action target");
    return v;
}
std::string SceneView::title() const { return str(spec_, "title"); }
std::string SceneView::view_id() const { return view_id_; }
Result<void> SceneView::load(std::string_view json) {
    view_id_.clear();
    auto v = validate_scene(json);
    if (!v) {
        spec_ = Value{};
        calc_.clear();
        detach();
        return Result<void>::err(v.error().code, v.error().message);
    }
    if (num(v.value(), "version") == 3) {
        if (!calc_.load(v.value())) { spec_ = Value{}; calc_.clear(); detach(); return Result<void>::err(ErrorCode::InvalidArgument,"invalid local app"); }
    } else calc_.clear();
    // Normalized scenes omit the wire view ID; retain only the validated
    // original identifier so frame verification/scroll restore bind exactly.
    const auto original=from_json(json,14);if(original)view_id_=str(original.value(),"view_id");
    spec_ = std::move(v.value());
    checked_.clear();
    labels_.clear();
    return Result<void>::ok();
}
void SceneView::render(lv_obj_t* parent) {
    detach();
    binding_count_ = 0;
    calc_binding_count_=0;
    if (calc_.active()) { calc_render(parent); return; }
    if (auto* r = spec_.find("root"))
        node(parent, *r);
    else
        text(parent, "This view could not be opened.");
}
bool SceneView::checked(std::string_view target) const {
    auto i = checked_.find(std::string(target));
    return i != checked_.end() && i->second;
}
bool SceneView::toggle(std::string_view target) {
    auto d = details_.find(std::string(target));
    if (d != details_.end()) {
        const bool next = !checked(target);
        checked_[std::string(target)] = next;
        if (next)
            lv_obj_remove_flag(d->second, LV_OBJ_FLAG_HIDDEN);
        else
            lv_obj_add_flag(d->second, LV_OBJ_FLAG_HIDDEN);
        return true;
    }
    auto i = labels_.find(std::string(target));
    if (i == labels_.end()) return false;
    const bool next = !checked(target);
    checked_[std::string(target)] = next;
    lv_label_set_text(i->second, next ? "Done" : "To do");
    return true;
}
void SceneView::clicked(lv_event_t* e) {
    auto* b = static_cast<Binding*>(lv_event_get_user_data(e));
    b->owner->toggle(b->target);
}
void SceneView::calc_clicked(lv_event_t* e) {
    auto* b=static_cast<CalcBinding*>(lv_event_get_user_data(e));
    if(b->owner->calc_.adjust(b->key,b->direction))b->owner->calc_refresh();
}
void SceneView::calc_refresh(){
    for(auto& [key,label]:calc_labels_){auto v=calc_.formatted(key);if(calc_buttons_.contains(key))lv_obj_set_style_text_font(label,v.size()>8?ui::default_font():&lv_font_montserrat_24,0);lv_label_set_text(label,v.c_str());}
    for(auto& [key,b]:calc_buttons_){
        if(calc_.can_adjust(key,-1))lv_obj_remove_state(b.minus,LV_STATE_DISABLED);else lv_obj_add_state(b.minus,LV_STATE_DISABLED);
        if(calc_.can_adjust(key,1))lv_obj_remove_state(b.plus,LV_STATE_DISABLED);else lv_obj_add_state(b.plus,LV_STATE_DISABLED);
    }
}
void SceneView::calc_render(lv_obj_t* parent){
    auto* root=container(parent);lv_obj_set_style_pad_row(root,8,0);
    for(const auto& n:calc_.spec().find("nodes")->as_list()){
        auto kind=str(n,"type"),key=str(n,"key");
        if(kind=="heading"||kind=="text"){text(root,str(n,"text"),kind=="heading",kind=="heading"?0xF1F3EF:0xA2B4B3);continue;}
        auto* card=container(root,true);lv_obj_set_style_pad_all(card,6,0);lv_obj_set_style_pad_row(card,2,0);
        text(card,str(n,"label"),false,0xA2B4B3);
        if(kind=="input"){
            auto* row=container(card);lv_obj_set_flex_flow(row,LV_FLEX_FLOW_ROW);lv_obj_set_style_pad_column(row,8,0);
            lv_obj_set_flex_align(row,LV_FLEX_ALIGN_START,LV_FLEX_ALIGN_CENTER,LV_FLEX_ALIGN_CENTER);
            auto make_button=[&](int d){auto* b=lv_button_create(row);lv_obj_set_size(b,60,52);lv_obj_set_style_radius(b,10,0);lv_obj_set_style_bg_color(b,wisp::shell::aurora::rgb(0x314441),0);if(wisp::shell::aurora::light){lv_obj_set_style_border_width(b,1,0);lv_obj_set_style_border_color(b,lv_color_hex(wisp::shell::aurora::outline(0x314441)),0);}auto* l=lv_label_create(b);lv_label_set_text(l,d<0?"-":"+");lv_obj_set_style_text_font(l,&lv_font_montserrat_24,0);lv_obj_center(l);auto& bind=calc_bindings_[calc_binding_count_++];bind={this,key,d};lv_obj_add_event_cb(b,calc_clicked,LV_EVENT_CLICKED,&bind);return b;};
            auto* minus=make_button(-1);auto* value=lv_label_create(row);lv_obj_set_flex_grow(value,1);lv_obj_set_style_text_font(value,&lv_font_montserrat_24,0);lv_obj_set_style_text_align(value,LV_TEXT_ALIGN_CENTER,0);lv_obj_set_style_text_color(value,wisp::shell::aurora::rgb(0xF1F3EF),0);lv_label_set_long_mode(value,LV_LABEL_LONG_DOT);lv_obj_set_height(value,30);
            auto* plus=make_button(1);calc_buttons_[key]={minus,plus};calc_labels_[key]=value;
        }else if(kind=="formula"){
            auto* val=text(card,calc_.formatted(key),true,0x73BDB1);lv_obj_set_style_text_font(val,&lv_font_montserrat_32,0);calc_labels_[key]=val;
        }
    }
    calc_refresh();
}
void SceneView::node(lv_obj_t* parent, const Value& v, bool half) {
    const auto type = str(v, "type"), name = str(v, "id");
    auto* o = container(parent, type == "card" || type == "metric" || type == "hero" || type == "pair" || (type=="chart"&&str(v,"style")=="line"));
    if (half) lv_obj_set_width(o, LV_PCT(48));
    if (type == "column" || type == "grid" || type == "card" || type == "list" || type == "rows" || type == "pairs") {
        if (type == "rows") lv_obj_set_style_pad_row(o, 2, 0);
        if (type == "pairs") lv_obj_set_style_pad_row(o,4,0);
        if (type == "grid") {
            lv_obj_set_flex_flow(o, LV_FLEX_FLOW_ROW_WRAP);
            lv_obj_set_style_pad_column(o, 8, 0);
        }
        for (const auto& x : v.find("children")->as_list()) node(o, x, type == "grid");
    } else if (type == "text" || type == "heading")
        text(o, str(v, "text"), type == "heading");
    else if (type == "pair") {
        lv_obj_set_style_pad_all(o,6,0);lv_obj_set_style_pad_top(o,4,0);lv_obj_set_style_pad_bottom(o,4,0);lv_obj_set_style_pad_row(o,1,0);
        auto* row=container(o);lv_obj_set_flex_flow(row,LV_FLEX_FLOW_ROW);lv_obj_set_style_pad_column(row,8,0);
        if(v.find("tag"))text(o,str(v,"tag"),false,0xA2B4B3);
        // Two equal flexible columns. Wrap instead of cropping labels or values on long content.
        auto column=[&](const char* l,const char* value){
            auto* col=container(row);lv_obj_set_width(col,LV_PCT(48));lv_obj_set_flex_grow(col,1);lv_obj_set_style_pad_row(col,0,0);
            auto* label=text(col,str(v,l),false,0xF1F3EF);lv_obj_set_height(label,LV_SIZE_CONTENT);
            auto* val=text(col,str(v,value),true,0x73BDB1);lv_obj_set_height(val,LV_SIZE_CONTENT);
        };
        column("first_label","first_value");column("second_label","second_value");
    }
    else if (type == "hero") {
        lv_obj_set_flex_flow(o,LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(o,LV_FLEX_ALIGN_START,LV_FLEX_ALIGN_CENTER,LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_all(o,10,0); lv_obj_set_style_pad_column(o,10,0);
        icon(o,str(v,"icon"),52);
        auto* c=container(o); lv_obj_set_flex_grow(c,1); lv_obj_set_style_pad_row(c,2,0);
        auto* val=text(c,str(v,"value"),true,0x73BDB1); lv_obj_set_style_text_font(val,&lv_font_montserrat_32,0);
        text(c,str(v,"text"),false,0xF1F3EF); text(c,str(v,"detail"),false,0xA2B4B3);
    } else if (type == "row") {
        render_row(o,v);
    } else if (type == "metric") {
        text(o, str(v, "value"), true, 0x73BDB1);
        text(o, str(v, "text"), false, 0xA2B4B3);
    } else if (type == "status") {
        text(o, str(v, "text"));
        labels_[name] = text(o, checked(name) ? "Done" : "To do", false, 0xDD9767);
    } else if (type == "progress") {
        text(o, str(v, "text"));
        bar(o, 100 * num(v, "value") / num(v, "maximum"));
    } else if (type == "chart") {
        if(str(v,"style")=="line")line_chart(o,v);
        else{
            text(o, str(v, "text"));
            for (const auto& point : v.find("points")->as_list()) {
                text(o, str(point, "label"), false, 0xA2B4B3);
                bar(o, num(point, "value"));
            }
        }
    } else if (type == "button") {
        lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_bg_color(o, wisp::shell::aurora::rgb(0x314441), 0);
        lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
        lv_obj_set_style_pad_all(o, 12, 0);
        lv_obj_set_style_radius(o, 14, 0);
        text(o, str(v, "text"));
        std::string target = str(v, "target");
        if (str(v, "action") == "toggle-details") {
            target = name;
            auto* detail = container(o);
            for (const auto& child : v.find("children")->as_list()) node(detail, child);
            details_[name] = detail;
            if (!checked(name)) lv_obj_add_flag(detail, LV_OBJ_FLAG_HIDDEN);
        }
        auto& b = bindings_[binding_count_++];
        b = {this, target};
        lv_obj_add_event_cb(o, clicked, LV_EVENT_CLICKED, &b);
    }
}
}  // namespace wisp::shell::dotdock
