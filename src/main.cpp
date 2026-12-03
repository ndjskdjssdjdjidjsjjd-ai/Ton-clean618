#include <Geode/Geode.hpp>
#include <Geode/modify/OptionsLayer.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/ui/GeodeUI.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>
#include <vector>

using namespace geode::prelude;

// ================= Texture quality =================

static int indexFromName(std::string const& q) {
    if (q == "Low") return 0;
    if (q == "High") return 2;
    return 1;
}

static std::string nameFromIndex(int i) {
    if (i <= 0) return "Low";
    if (i >= 2) return "High";
    return "Medium";
}

static int currentIndex() {
    float s = CCDirector::get()->getContentScaleFactor();
    if (s >= 3.5f) return 2;
    if (s >= 1.5f) return 1;
    return 0;
}

$execute {
    listenForSettingChanges<std::string>("texture-quality", [](std::string q) {
        auto gm = GameManager::get();
        int offset = gm->m_texQuality - currentIndex();
        int wanted = offset + indexFromName(q);
        if (gm->m_texQuality == wanted) return;

        gm->m_texQuality = wanted;
        gm->doQuickSave();
        FLAlertLayer::create(
            "Graphics",
            "Texture quality saved. Restart the game to apply it.",
            "OK"
        )->show();
    });
}

class $modify(GfxOptionsLayer, OptionsLayer) {
    void customSetup() {
        OptionsLayer::customSetup();

        auto spr = ButtonSprite::create("Graphics");
        auto btn = CCMenuItemSpriteExtra::create(
            spr, this, menu_selector(GfxOptionsLayer::onGraphics)
        );
        btn->setID("graphics-settings-button"_spr);

        CCNode* menu = m_buttonMenu;
        if (!menu) return;
        menu->addChild(btn);

        auto win = CCDirector::get()->getWinSize();
        btn->setPosition(menu->convertToNodeSpace(
            CCPoint(win.width - 70.f, win.height * 0.3f)
        ));
    }

    void onGraphics(CCObject*) {
        Mod::get()->setSettingValue<std::string>(
            "texture-quality", nameFromIndex(currentIndex())
        );
        openSettingsPopup(Mod::get());
    }
};

// ================= Animated TON 618 =================

namespace {
    constexpr int TEX = 384;
    constexpr float PI = 3.14159265f;

    struct Px { float r, g, b, a; };

    float sstep(float a, float b, float v) {
        float t = std::clamp((v - a) / (b - a), 0.f, 1.f);
        return t * t * (3.f - 2.f * t);
    }

    float hash2(float i, float j) {
        float s = std::sin(i * 127.1f + j * 311.7f) * 43758.5453f;
        return s - std::floor(s);
    }

    float vnoise(float u, float v, int K) {
        float iu = std::floor(u), iv = std::floor(v);
        float fu = u - iu, fv = v - iv;
        fu = fu * fu * (3.f - 2.f * fu);
        fv = fv * fv * (3.f - 2.f * fv);
        auto wrap = [K](float i) {
            int n = static_cast<int>(i) % K;
            if (n < 0) n += K;
            return static_cast<float>(n);
        };
        float a = hash2(wrap(iu), iv);
        float b = hash2(wrap(iu + 1.f), iv);
        float c = hash2(wrap(iu), iv + 1.f);
        float d = hash2(wrap(iu + 1.f), iv + 1.f);
        return (a * (1.f - fu) + b * fu) * (1.f - fv) + (c * (1.f - fu) + d * fu) * fv;
    }

    float streak(float th, float q, int K, float M, float shear, float seed) {
        float u = (th / (2.f * PI) + 0.5f) * K + q * shear * K;
        return vnoise(u, q * M + seed, K);
    }

    float mix(float a, float b, float t) { return a + (b - a) * t; }

    Px grad(float t) {
        t = std::clamp(t, 0.f, 1.f);
        const float in[3] = {1.0f, 0.95f, 0.75f};
        const float mid[3] = {1.0f, 0.58f, 0.14f};
        const float out[3] = {0.6f, 0.16f, 0.02f};
        Px p{0, 0, 0, 1};
        if (t < 0.5f) {
            float k = t * 2.f;
            p.r = mix(in[0], mid[0], k); p.g = mix(in[1], mid[1], k); p.b = mix(in[2], mid[2], k);
        } else {
            float k = (t - 0.5f) * 2.f;
            p.r = mix(mid[0], out[0], k); p.g = mix(mid[1], out[1], k); p.b = mix(mid[2], out[2], k);
        }
        return p;
    }

    void over(Px& base, float cr, float cg, float cb, float al) {
        float na = al + base.a * (1.f - al);
        if (na < 1e-6f) return;
        base.r = (cr * al + base.r * base.a * (1.f - al)) / na;
        base.g = (cg * al + base.g * base.a * (1.f - al)) / na;
        base.b = (cb * al + base.b * base.a * (1.f - al)) / na;
        base.a = na;
    }

    template <class F>
    CCTexture2D* makeLayer(F fn) {
        std::vector<uint8_t> data(static_cast<size_t>(TEX) * TEX * 4);
        for (int py = 0; py < TEX; ++py) {
            for (int px = 0; px < TEX; ++px) {
                float x = (px + 0.5f) / TEX * 2.f - 1.f;
                float y = -((py + 0.5f) / TEX * 2.f - 1.f);
                Px p = fn(x, y);
                size_t i = (static_cast<size_t>(py) * TEX + px) * 4;
                data[i + 0] = static_cast<uint8_t>(std::clamp(p.r, 0.f, 1.f) * 255.f + 0.5f);
                data[i + 1] = static_cast<uint8_t>(std::clamp(p.g, 0.f, 1.f) * 255.f + 0.5f);
                data[i + 2] = static_cast<uint8_t>(std::clamp(p.b, 0.f, 1.f) * 255.f + 0.5f);
                data[i + 3] = static_cast<uint8_t>(std::clamp(p.a, 0.f, 1.f) * 255.f + 0.5f);
            }
        }
        auto tex = new CCTexture2D();
        tex->initWithData(
            data.data(), kCCTexture2DPixelFormat_RGBA8888, TEX, TEX,
            CCSize(static_cast<float>(TEX), static_cast<float>(TEX))
        );
        return tex;
    }

    CCTexture2D* glowTex() {
        static CCTexture2D* t = nullptr;
        if (!t) t = makeLayer([](float x, float y) {
            float r = std::sqrt(x * x + y * y);
            float a = 0.55f * std::exp(-(r / 0.5f) * (r / 0.5f)) * (1.f - sstep(0.85f, 1.f, r));
            return Px{1.0f, 0.5f, 0.1f, a};
        });
        return t;
    }

    CCTexture2D* diskATex() {
        static CCTexture2D* t = nullptr;
        if (!t) t = makeLayer([](float x, float y) {
            float r = std::sqrt(x * x + y * y);
            float th = std::atan2(y, x);
            float q = std::clamp((r - 0.28f) / 0.72f, 0.f, 1.f);
            float base = std::pow(1.f - q, 1.3f) * sstep(0.265f, 0.30f, r) * (r < 1.f ? 1.f : 0.f);
            float n = 0.25f + 0.95f * (0.6f * streak(th, q, 6, 9.f, 0.6f, 0.f)
                                      + 0.4f * streak(th, q, 13, 22.f, 0.8f, 5.f));
            Px p = grad(q * 1.5f);
            p.a = std::clamp(base * n * 1.15f, 0.f, 1.f);
            return p;
        });
        return t;
    }

    CCTexture2D* diskBTex() {
        static CCTexture2D* t = nullptr;
        if (!t) t = makeLayer([](float x, float y) {
            float r = std::sqrt(x * x + y * y);
            float th = std::atan2(y, x);
            float q = std::clamp((r - 0.28f) / 0.72f, 0.f, 1.f);
            float n = std::pow(streak(th, q, 18, 38.f, 1.0f, 11.f), 1.6f) * 1.6f;
            float a = std::pow(1.f - q, 1.9f) * sstep(0.27f, 0.31f, r) * (r < 1.f ? 1.f : 0.f) * n;
            return Px{1.0f, 0.88f, 0.6f, std::clamp(a, 0.f, 1.f)};
        });
        return t;
    }

    CCTexture2D* coreTex() {
        static CCTexture2D* t = nullptr;
        if (!t) t = makeLayer([](float x, float y) {
            float r = std::sqrt(x * x + y * y);
            Px p{0.f, 0.f, 0.f, 1.f - sstep(0.255f, 0.275f, r)};
            const float phi = -0.45f;
            float u = x * std::cos(phi) + y * std::sin(phi);
            float v = -x * std::sin(phi) + y * std::cos(phi);
            float band = std::exp(-(v / 0.05f) * (v / 0.05f))
                       * std::pow(std::clamp(1.f - std::fabs(u) / 0.95f, 0.f, 1.f), 1.4f)
                       * sstep(0.27f, 0.33f, r);
            float dr = (r - 0.345f) / 0.009f;
            float arc = std::exp(-dr * dr) * sstep(-0.1f, 0.7f, y / std::max(r, 1e-4f)) * 0.8f;
            float rr = (r - 0.285f) / 0.013f;
            float ring = std::exp(-rr * rr);
            over(p, 1.0f, 0.82f, 0.5f, std::clamp(band * 0.95f, 0.f, 1.f));
            over(p, 1.0f, 0.85f, 0.55f, std::clamp(arc, 0.f, 1.f));
            over(p, 1.0f, 0.93f, 0.75f, std::clamp(ring, 0.f, 1.f));
            return p;
        });
        return t;
    }

    void addTon618(CCNode* menu) {
        CCNode* bg = menu->getChildByID("main-menu-bg");
        if (!bg) return;

        // Darken the menu background
        if (auto spr = typeinfo_cast<CCSprite*>(bg)) {
            spr->setColor(ccc3(18, 14, 22));
        }

        auto win = CCDirector::get()->getWinSize();

        // Everything is a child of the background, so it draws above it
        // but below the menu buttons. Local units = screen points.
        auto root = CCNode::create();
        root->setID("ton618-root"_spr);
        root->setPosition(bg->convertToNodeSpace(CCPointZero));
        root->setScaleX(1.f / bg->getScaleX());
        root->setScaleY(1.f / bg->getScaleY());
        bg->addChild(root, 1);

        // Stars
        auto stars = CCDrawNode::create();
        std::mt19937 rng(618);
        auto rnd = [&rng]() { return (rng() % 10000) / 10000.f; };
        for (int i = 0; i < 150; ++i) {
            float x = rnd() * win.width;
            float y = rnd() * win.height;
            float rad = 0.4f + rnd() * 0.8f;
            float a = 0.25f + rnd() * 0.65f;
            stars->drawDot(CCPoint(x, y), rad, ccc4f(1.f, 1.f, 1.f, a));
        }
        root->addChild(stars, 0);

        // Black hole layers
        CCPoint center(win.width * 0.5f, win.height * 0.52f);
        float scale = (win.height * 1.15f) / static_cast<float>(TEX);

        auto makeSprite = [&](CCTexture2D* tex, int z) {
            auto s = CCSprite::createWithTexture(tex);
            s->setPosition(center);
            s->setScale(scale);
            root->addChild(s, z);
            return s;
        };

        auto glow = makeSprite(glowTex(), 1);
        auto diskA = makeSprite(diskATex(), 2);
        auto diskB = makeSprite(diskBTex(), 3);
        makeSprite(coreTex(), 4);

        glow->runAction(CCRepeatForever::create(CCSequence::create(
            CCEaseSineInOut::create(CCScaleTo::create(2.5f, scale * 1.08f)),
            CCEaseSineInOut::create(CCScaleTo::create(2.5f, scale)),
            nullptr
        )));
        diskA->runAction(CCRepeatForever::create(CCRotateBy::create(60.f, 360.f)));
        diskB->runAction(CCRepeatForever::create(CCRotateBy::create(28.f, -360.f)));
    }
}

class $modify(GfxMenuLayer, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;
        if (Mod::get()->getSettingValue<bool>("ton618")) {
            addTon618(this);
        }
        return true;
    }
};
