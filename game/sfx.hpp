// the game's own sound effects, synthesised at start-up (no files): crash, near-miss whoosh, horn,
// countdown beeps and the checkpoint chime. The engine itself is the simulator's sound.
#pragma once

namespace tr {

struct sfx {
    sf::SoundBuffer crashB, whooshB, hornB, beepB, goB, chimeB, squealB;
    std::vector<std::unique_ptr<sf::Sound>> voices;
    std::unique_ptr<sf::Sound> squeal;  // looped, its volume follows how hard the tyres slide
    bool on = true;
    float volume = 1.f;  // the effects slider, 0..1

    static bool make(sf::SoundBuffer &b, const std::vector<float> &x) {
        std::vector<std::int16_t> s(x.size());
        for (std::size_t i = 0; i < x.size(); i++) s[i] = static_cast<std::int16_t>(std::clamp(x[i], -1.f, 1.f) * 28000.f);
        return b.loadFromSamples(s.data(), s.size(), 1, 44100, {sf::SoundChannel::Mono});
    }

    void build(bool enabled) {
        on = enabled;
        if (!on) return;
        const float R = 44100.f;
        std::mt19937 g(7);
        std::uniform_real_distribution<float> n(-1.f, 1.f);
        {  // crash: a thump, crunching noise and tinkling glass
            std::vector<float> x(static_cast<std::size_t>(R * 1.4f));
            float lp = 0.f;
            for (std::size_t i = 0; i < x.size(); i++) {
                float t = i / R;
                lp += 0.25f * (n(g) - lp);
                float thump = std::sin(2 * PI * 55.f * t) * std::exp(-t * 9.f);
                float crunch = lp * std::exp(-t * 3.2f) * 1.4f;
                float glass = (t > 0.08f ? n(g) * std::exp(-(t - 0.08f) * 6.f) * 0.25f * (std::sin(2 * PI * 4200.f * t) > 0.6f ? 1.f : 0.2f) : 0.f);
                x[i] = 0.9f * thump + crunch + glass;
            }
            make(crashB, x);
        }
        {  // whoosh: band-passed noise swelling and fading
            std::vector<float> x(static_cast<std::size_t>(R * 0.55f));
            float a = 0.f, b = 0.f;
            for (std::size_t i = 0; i < x.size(); i++) {
                float t = i / R, env = std::sin(PI * t / 0.55f);
                a += 0.12f * (n(g) - a);
                b += 0.5f * (a - b);
                x[i] = (a - b) * 3.0f * env * env;
            }
            make(whooshB, x);
        }
        {  // horn: two detuned square-ish tones
            std::vector<float> x(static_cast<std::size_t>(R * 0.45f));
            for (std::size_t i = 0; i < x.size(); i++) {
                float t = i / R, env = std::min(1.f, t * 40.f) * std::min(1.f, (0.45f - t) * 30.f);
                float s = std::tanh(3.f * std::sin(2 * PI * 415.f * t)) + std::tanh(3.f * std::sin(2 * PI * 494.f * t));
                x[i] = 0.25f * s * env;
            }
            make(hornB, x);
        }
        auto tone = [&](sf::SoundBuffer &b, float f, float len, float f2 = 0.f) {
            std::vector<float> x(static_cast<std::size_t>(R * len));
            for (std::size_t i = 0; i < x.size(); i++) {
                float t = i / R, env = std::exp(-t * 5.f) * std::min(1.f, t * 200.f);
                x[i] = 0.4f * env * (std::sin(2 * PI * f * t) + (f2 > 0 ? 0.6f * std::sin(2 * PI * f2 * t) : 0.f));
            }
            make(b, x);
        };
        {  // tyre squeal: a wavering ~900 Hz howl with a little rasp; whole cycles in 1 s so it loops
            std::vector<float> x(static_cast<std::size_t>(R));
            float a = 0.f, ph = 0.f;
            for (std::size_t i = 0; i < x.size(); i++) {
                float t = i / R;
                float f = 900.f + 60.f * std::sin(2 * PI * 6.f * t) + 25.f * std::sin(2 * PI * 17.f * t);
                ph += 2 * PI * f / R;
                a += 0.3f * (n(g) - a);
                float edge = std::min(1.f, std::min(t, 1.f - t) * 200.f);  // the noise's seam
                x[i] = 0.35f * std::sin(ph) * (0.75f + 0.25f * std::sin(2 * PI * 23.f * t)) + 0.12f * a * edge;
            }
            make(squealB, x);
        }
        tone(beepB, 660.f, 0.25f);
        tone(goB, 990.f, 0.5f);
        tone(chimeB, 880.f, 0.7f, 1320.f);
    }

    // 0 = silent .. 1 = a full slide
    void setSqueal(float amount) {
        if (!on || amount < 0.02f) {
            if (squeal && squeal->getStatus() == sf::Sound::Status::Playing) squeal->pause();
            return;
        }
        if (!squeal) {
            squeal = std::make_unique<sf::Sound>(squealB);
            squeal->setLooping(true);
        }
        squeal->setVolume(70.f * std::min(amount, 1.f) * volume);
        squeal->setPitch(0.9f + 0.2f * std::min(amount, 1.f));
        if (squeal->getStatus() != sf::Sound::Status::Playing) squeal->play();
    }

    void play(const sf::SoundBuffer &b, float vol = 100.f, float pitch = 1.f) {
        if (!on) return;
        voices.erase(std::remove_if(voices.begin(), voices.end(), [](const std::unique_ptr<sf::Sound> &s) { return s->getStatus() == sf::Sound::Status::Stopped; }), voices.end());
        if (voices.size() > 12) return;
        voices.push_back(std::make_unique<sf::Sound>(b));
        voices.back()->setVolume(vol * volume);
        voices.back()->setPitch(pitch);
        voices.back()->play();
    }
};

}  // namespace tr
