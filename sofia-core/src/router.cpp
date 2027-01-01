#include "sofia/router.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace sofia {

namespace {

std::string trim(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) ++start;
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) --end;
    return s.substr(start, end - start);
}

std::string to_lower(const std::string& s) {
    std::string out = s;
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return out;
}

bool starts_with_word(const std::string& lower, const std::string& prefix) {
    if (lower == prefix) return true;
    return lower.size() > prefix.size() &&
           lower.compare(0, prefix.size(), prefix) == 0 &&
           std::isspace(static_cast<unsigned char>(lower[prefix.size()]));
}

// ============================================================================
// Safe Recursive-Descent Math Evaluator (with SI engineering prefixes)
// Supports: + - * / ^ ( ) and k, M, G, m, u, n, p suffixes (e.g. 10k, 100n)
// ============================================================================

class MathParser {
public:
    explicit MathParser(const std::string& expr) : s_(expr) {}

    bool evaluate(double& out) {
        pos_ = 0;
        ok_ = true;
        double val = parse_expr();
        skip_ws();
        if (!ok_ || pos_ != s_.size() || !std::isfinite(val)) return false;
        out = val;
        return true;
    }

private:
    void skip_ws() {
        while (pos_ < s_.size() && std::isspace(static_cast<unsigned char>(s_[pos_]))) ++pos_;
    }

    double parse_expr() {
        double left = parse_term();
        while (ok_) {
            skip_ws();
            if (pos_ < s_.size() && s_[pos_] == '+') {
                ++pos_;
                left += parse_term();
            } else if (pos_ < s_.size() && s_[pos_] == '-') {
                ++pos_;
                left -= parse_term();
            } else {
                break;
            }
        }
        return left;
    }

    double parse_term() {
        double left = parse_power();
        while (ok_) {
            skip_ws();
            if (pos_ < s_.size() && s_[pos_] == '*') {
                ++pos_;
                left *= parse_power();
            } else if (pos_ < s_.size() && s_[pos_] == '/') {
                ++pos_;
                double rhs = parse_power();
                if (rhs == 0.0) {
                    ok_ = false;
                    return 0.0;
                }
                left /= rhs;
            } else {
                break;
            }
        }
        return left;
    }

    double parse_power() {
        double base = parse_unary();
        skip_ws();
        if (ok_ && pos_ < s_.size() && s_[pos_] == '^') {
            ++pos_;
            double exp = parse_power();
            return std::pow(base, exp);
        }
        return base;
    }

    double parse_unary() {
        skip_ws();
        if (pos_ < s_.size() && s_[pos_] == '+') {
            ++pos_;
            return parse_unary();
        }
        if (pos_ < s_.size() && s_[pos_] == '-') {
            ++pos_;
            return -parse_unary();
        }
        return parse_primary();
    }

    double parse_primary() {
        skip_ws();
        if (pos_ >= s_.size()) {
            ok_ = false;
            return 0.0;
        }
        if (s_[pos_] == '(') {
            ++pos_;
            double val = parse_expr();
            skip_ws();
            if (pos_ >= s_.size() || s_[pos_] != ')') {
                ok_ = false;
                return 0.0;
            }
            ++pos_;
            return val;
        }
        // Constants: pi
        if (pos_ + 2 <= s_.size() &&
            std::tolower(static_cast<unsigned char>(s_[pos_])) == 'p' &&
            std::tolower(static_cast<unsigned char>(s_[pos_ + 1])) == 'i' &&
            (pos_ + 2 == s_.size() || !std::isalpha(static_cast<unsigned char>(s_[pos_ + 2])))) {
            pos_ += 2;
            return 3.14159265358979323846;
        }

        size_t start = pos_;
        bool has_digit = false;
        while (pos_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[pos_]))) {
            has_digit = true;
            ++pos_;
        }
        if (pos_ < s_.size() && s_[pos_] == '.') {
            ++pos_;
            while (pos_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[pos_]))) {
                has_digit = true;
                ++pos_;
            }
        }
        if (!has_digit) {
            ok_ = false;
            return 0.0;
        }

        // Optional scientific notation e.g. 1e-6
        if (pos_ < s_.size() && (s_[pos_] == 'e' || s_[pos_] == 'E')) {
            size_t e_pos = pos_++;
            if (pos_ < s_.size() && (s_[pos_] == '+' || s_[pos_] == '-')) ++pos_;
            bool exp_digits = false;
            while (pos_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[pos_]))) {
                exp_digits = true;
                ++pos_;
            }
            if (!exp_digits) pos_ = e_pos;
        }

        double value = std::strtod(s_.substr(start, pos_ - start).c_str(), nullptr);

        // Optional SI prefix (k, M, G, m, u, n, p)
        if (pos_ < s_.size()) {
            double mult = 1.0;
            switch (s_[pos_]) {
                case 'G': mult = 1e9; break;
                case 'M': mult = 1e6; break;
                case 'k': case 'K': mult = 1e3; break;
                case 'm': mult = 1e-3; break;
                case 'u': mult = 1e-6; break;
                case 'n': mult = 1e-9; break;
                case 'p': mult = 1e-12; break;
                default: mult = 0.0; break;
            }
            if (mult != 0.0) {
                ++pos_;
                value *= mult;
            }
        }
        return value;
    }

    const std::string& s_;
    size_t pos_ = 0;
    bool ok_ = true;
};

std::string format_number(double v) {
    std::ostringstream oss;
    if (std::fabs(v) >= 1e-4 && std::fabs(v) < 1e9) {
        oss << std::fixed << std::setprecision(6) << v;
        std::string s = oss.str();
        if (s.find('.') != std::string::npos) {
            while (!s.empty() && s.back() == '0') s.pop_back();
            if (!s.empty() && s.back() == '.') s.pop_back();
        }
        return s;
    }
    oss << std::scientific << std::setprecision(4) << v;
    return oss.str();
}

std::string format_engineering(double v, const std::string& unit) {
    double abs_v = std::fabs(v);
    struct Prefix { double scale; const char* sym; };
    constexpr Prefix kPrefixes[] = {
        {1e9, "G"}, {1e6, "M"}, {1e3, "k"}, {1.0, ""},
        {1e-3, "m"}, {1e-6, "u"}, {1e-9, "n"}, {1e-12, "p"}
    };
    for (const auto& p : kPrefixes) {
        if (abs_v >= p.scale || p.scale == 1e-12) {
            std::ostringstream oss;
            oss << std::fixed << std::setprecision(2) << (v / p.scale) << " " << p.sym << unit;
            return oss.str();
        }
    }
    return format_number(v) + " " + unit;
}

bool looks_like_math(const std::string& s) {
    bool has_op = false;
    bool has_digit = false;
    for (char c : s) {
        if (std::isdigit(static_cast<unsigned char>(c))) has_digit = true;
        if (c == '+' || c == '-' || c == '*' || c == '/' || c == '^') has_op = true;
    }
    return has_digit && has_op;
}

}  // namespace

RouterResponse Tier0Router::handle(
    const std::string& raw_input,
    Vault& vault,
    const DeviceState& state,
    uint64_t now_epoch_ms) {
    const auto t0 = std::chrono::steady_clock::now();
    RouterResponse resp;
    const std::string input = trim(raw_input);
    const std::string lower = to_lower(input);

    auto finish = [&](std::string text, ResponseSource src, bool should_lock = false) {
        const auto t1 = std::chrono::steady_clock::now();
        resp.text = std::move(text);
        resp.source = src;
        resp.should_lock_vault = should_lock;
        resp.latency_us = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();
        return resp;
    };

    if (input.empty()) {
        return finish("Listening.", ResponseSource::LocalTier0);
    }

    // 1. Lock vault immediately
    if (lower == "lock" || lower == "lock vault") {
        vault.lock();
        return finish("Vault locked. Keys wiped from RAM.", ResponseSource::System, true);
    }

    // 2. Help
    if (lower == "help" || lower == "?") {
        return finish(
            "Tier-0 commands:\n"
            "- status — live hardware & vault telemetry\n"
            "- remember <text> — store encrypted note\n"
            "- vip <name> | <note> — save VIP contact rule\n"
            "- find <query> — search encrypted vault\n"
            "- calc <expr> / rc <R> <C> — instant math (SI: k,M,m,u,n,p)\n"
            "- lock — zero keys & lock vault",
            ResponseSource::LocalTier0);
    }

    // 3. Hardware & Vault status
    if (lower == "status" || lower == "telemetry" || lower == "body") {
        std::ostringstream oss;
        oss << state.device_model << " | " << state.fold_posture;
        if (state.battery_pct >= 0) {
            oss << " | Battery " << state.battery_pct << "%" << (state.charging ? " (charging)" : "");
        }
        if (state.bt_headphones_connected) {
            oss << " | BT audio: " << (state.bt_device_name.empty() ? "Connected" : state.bt_device_name);
        } else {
            oss << " | BT audio: None";
        }
        oss << " | " << state.motion_context;
        if (state.gps_speed_kmh >= 0.0f) {
            oss << " (" << std::fixed << std::setprecision(1) << state.gps_speed_kmh << " km/h)";
        }
        oss << " | Firewall: " << firewall_mode_to_string(state.firewall_mode);
        oss << " | Vault: " << (vault.is_unlocked()
            ? ("UNLOCKED (" + std::to_string(vault.entry_count()) + " entries)")
            : "LOCKED");
        return finish(oss.str(), ResponseSource::Telemetry);
    }

    // 4. RC Filter quick electronics helper: rc <R> <C>
    if (starts_with_word(lower, "rc")) {
        std::istringstream iss(trim(input.substr(2)));
        std::string r_str, c_str;
        iss >> r_str >> c_str;
        double r_val = 0.0, c_val = 0.0;
        if (!r_str.empty() && !c_str.empty() &&
            MathParser(r_str).evaluate(r_val) && MathParser(c_str).evaluate(c_val) &&
            r_val > 0.0 && c_val > 0.0) {
            double tau = r_val * c_val;
            double fc = 1.0 / (2.0 * 3.14159265358979323846 * tau);
            return finish(
                "fc = " + format_engineering(fc, "Hz") + ", tau = " + format_engineering(tau, "s") + ".",
                ResponseSource::LocalTier0);
        }
        return finish("Usage: rc <R> <C>  (example: rc 10k 100n)", ResponseSource::LocalTier0);
    }

    // 5. Remember / Note
    if (starts_with_word(lower, "remember") || starts_with_word(lower, "note") || starts_with_word(lower, "save")) {
        if (!vault.is_unlocked()) {
            return finish("Vault locked. Unlock first.", ResponseSource::Vault);
        }
        size_t sp = input.find(' ');
        std::string body = (sp == std::string::npos) ? "" : trim(input.substr(sp + 1));
        if (body.empty()) {
            return finish("Nothing to store. Usage: remember <text>", ResponseSource::Vault);
        }
        std::string title = body.size() > 36 ? body.substr(0, 36) + "..." : body;
        uint64_t id = vault.add_entry(VaultCategory::Memory, title, body, now_epoch_ms);
        if (id == 0) {
            return finish("Vault write failed.", ResponseSource::Vault);
        }
        return finish("Stored in Vault (#" + std::to_string(id) + ").", ResponseSource::Vault);
    }

    // 6. VIP contact entry: vip <name> | <note>
    if (starts_with_word(lower, "vip")) {
        if (!vault.is_unlocked()) {
            return finish("Vault locked. Unlock first.", ResponseSource::Vault);
        }
        size_t sp = input.find(' ');
        std::string body = (sp == std::string::npos) ? "" : trim(input.substr(sp + 1));
        if (body.empty()) {
            return finish("Usage: vip <name> | <rule or app>", ResponseSource::Vault);
        }
        std::string name = body;
        std::string note = "Priority contact";
        size_t bar = body.find('|');
        if (bar != std::string::npos) {
            name = trim(body.substr(0, bar));
            note = trim(body.substr(bar + 1));
        }
        uint64_t id = vault.add_entry(VaultCategory::VipContact, name, note, now_epoch_ms);
        if (id == 0) return finish("Vault write failed.", ResponseSource::Vault);
        return finish("VIP saved: " + name + " (#" + std::to_string(id) + ").", ResponseSource::Vault);
    }

    // 7. Find / Recall in Vault
    if (starts_with_word(lower, "find") || starts_with_word(lower, "recall")) {
        if (!vault.is_unlocked()) {
            return finish("Vault locked. Unlock first.", ResponseSource::Vault);
        }
        size_t sp = input.find(' ');
        std::string query = (sp == std::string::npos) ? "" : trim(input.substr(sp + 1));
        auto hits = vault.search(query);
        if (hits.empty()) {
            return finish("No Vault matches for \"" + query + "\".", ResponseSource::Vault);
        }
        std::ostringstream oss;
        oss << hits.size() << (hits.size() == 1 ? " match:" : " matches:");
        size_t shown = 0;
        for (const auto& h : hits) {
            if (shown++ >= 5) break;
            oss << "\n[" << category_to_string(h.category) << " #" << h.id << "] " << h.content;
        }
        return finish(oss.str(), ResponseSource::Vault);
    }

    // 8. List Vault
    if (lower == "list" || lower == "vault" || lower == "list vault") {
        if (!vault.is_unlocked()) {
            return finish("Vault locked.", ResponseSource::Vault);
        }
        auto all = vault.list_entries();
        if (all.empty()) {
            return finish("Vault is empty.", ResponseSource::Vault);
        }
        std::ostringstream oss;
        oss << all.size() << (all.size() == 1 ? " entry:" : " entries:");
        size_t shown = 0;
        for (auto it = all.rbegin(); it != all.rend() && shown < 5; ++it, ++shown) {
            oss << "\n[" << category_to_string(it->category) << " #" << it->id << "] " << it->title;
        }
        return finish(oss.str(), ResponseSource::Vault);
    }

    // 9. Math evaluator: explicit `calc <expr>` or inline expression
    if (starts_with_word(lower, "calc")) {
        std::string expr = trim(input.substr(4));
        double val = 0.0;
        if (!expr.empty() && MathParser(expr).evaluate(val)) {
            return finish(format_number(val), ResponseSource::LocalTier0);
        }
        return finish("Invalid expression.", ResponseSource::LocalTier0);
    }

    if (looks_like_math(input)) {
        double val = 0.0;
        if (MathParser(input).evaluate(val)) {
            return finish(format_number(val), ResponseSource::LocalTier0);
        }
    }

    // 10. Honest Stage-1 fallback (zero fabrication)
    return finish(
        "Tier-0 core online — on-device SLM planner arrives in Stage 3. "
        "Try `status`, `remember <note>`, `find <query>`, `rc 10k 100n`, or `help`.",
        ResponseSource::LocalTier0);
}

std::string response_source_to_string(ResponseSource src) {
    switch (src) {
        case ResponseSource::LocalTier0: return "LOCAL";
        case ResponseSource::Vault: return "VAULT";
        case ResponseSource::Telemetry: return "TELEMETRY";
        case ResponseSource::System: return "SYSTEM";
    }
    return "LOCAL";
}

}  // namespace sofia

