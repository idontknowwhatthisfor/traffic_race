// the player's vehicle: one of the engine simulator's engines (engineSim: cylinders, ECU, clutch,
// gearbox and the vehicle it pushes) with its synthesised sound, stepped at the physics rate. The
// game reads the road speed from the simulation and only adds the steering across the lanes.
#pragma once

namespace tr {

struct playerVehicle {
    const engineType *type = nullptr;
    engineModel eng;
    engineSim sim;
    exhaustLayout layout;
    std::unique_ptr<engineSound> snd;
    std::unique_ptr<engineAudio> audio;
    double accum = 0.0;
    double pedal = 0.0;
    bool brake = false;
    float lastSample = 0.f;
    double soundSq = 0.0, soundPeak = 0.0;  // what the run's sound measured (the --test report)
    long long soundCount = 0;
    std::unique_ptr<dynoSweep> dyno;  // full-throttle sweep on a worker thread, for the peak-power rpm

    // loads the engine's mesh (the firing order and cylinder geometry come from it) and sets the
    // simulation up exactly as the simulator does
    bool load(const engineType &t, const std::string &engsimDir, std::string &err) {
        type = &t;
        try {
            eng = loadEngine(engsimDir + "/" + t.meshFile);
        } catch (const std::exception &ex) {
            err = std::string(ex.what()) + " (build the engine simulator first: make -C " + engsimDir + ")";
            return false;
        }
        try {
            setupSim(sim, eng, t, eng.cyls[0].theta0);
        } catch (const std::exception &ex) {
            err = ex.what();
            return false;
        }
        sim.drive.dct = true;  // manual (T) works like a dual-clutch box: no clutch pedal needed
        layout = {};
        if (t.exhaust) layout = t.exhaust(eng);
        snd = std::make_unique<engineSound>(1.0 / PHYS_DT, sim, t.exhaust ? &layout : nullptr);
        snd->setScene(eng, t.exhaust ? &layout : nullptr);
        baseBrake = sim.drive.P.brakeDecel;
        dyno = std::make_unique<dynoSweep>();
        dyno->start(sim);
        return true;
    }

    void startAudio(bool mute) {
        audio.reset();
        if (mute) return;
        audio = std::make_unique<engineAudio>();
        audio->play();
    }
    void stopAudio() { audio.reset(); }

    // physics + sound for dt seconds of game time
    void advance(double dt) {
        accum += std::min(dt, 0.1);
        sim.pedalTarget = pedal;
        sim.drive.brake = brake;
        while (accum >= PHYS_DT) {
            sim.step(PHYS_DT);
            float smp = snd->sample(sim);
            lastSample = smp;
            soundSq += static_cast<double>(smp) * smp;
            soundPeak = std::max(soundPeak, static_cast<double>(std::fabs(smp)));
            soundCount++;
            if (audio) audio->ring.push(audioFrame{smp, smp});
            accum -= PHYS_DT;
        }
    }

    // off-line (faster than real time, no audio): crank the engine, let it idle, then accelerate to
    // `kmh` so the run starts rolling, like the game this is modelled on
    void preroll(double kmh) {
        double t = 0.0;
        auto run = [&](double until, auto &&control) {
            for (; t < until; t += PHYS_DT) {
                control();
                sim.step(PHYS_DT);
                snd->sample(sim);
            }
        };
        run(1.0, [&] { sim.starter = true; sim.pedalTarget = 0.0; });
        sim.starter = false;
        run(1.6, [&] { sim.pedalTarget = 0.0; });
        // full throttle until the speed is reached (at most 25 s), then hold it
        double limit = t + 25.0;
        for (; t < limit && sim.drive.v * 3.6 < kmh; t += PHYS_DT) {
            sim.pedalTarget = 1.0;
            sim.step(PHYS_DT);
            snd->sample(sim);
        }
        run(t + 0.4, [&] { sim.pedalTarget = cruisePedal(kmh); });
    }

    double cruisePedal(double kmh) const {
        double err = kmh - sim.drive.v * 3.6;
        return std::clamp(0.25 + 0.06 * err, 0.0, 1.0);
    }

    double speed() const { return sim.drive.v; }          // m/s
    double kmh() const { return sim.drive.v * 3.6; }
    double rpm() const { return sim.rpm(); }
    // the rpm of peak power, once the dyno sweep has finished (0 until then)
    double peakPowerRpm() const {
        if (!dyno || dyno->done.load(std::memory_order_acquire) < static_cast<int>(dyno->rpm.size())) return 0.0;
        std::size_t best = 0;
        for (std::size_t k = 1; k < dyno->kw.size(); k++)
            if (dyno->kw[k] > dyno->kw[best]) best = k;
        return dyno->rpm.empty() ? 0.0 : dyno->rpm[best];
    }
    int gear() const { return sim.drive.gear; }
    bool isBike() const { return type && type->bike; }

    // the brakes: the simulator's (a fixed deceleration) made BRAKE_BOOST stronger, capped by the
    // road's grip, but never below what BRAKE_MIN_MU would give, so snow and sand still stop the car
    static constexpr double BRAKE_BOOST = 1.3, BRAKE_MIN_MU = 0.8;
    double baseBrake = 8.0;
    double gripBrake = 8.0;
    void setGrip(double mu) { sim.drive.P.brakeDecel = gripBrake = std::min(BRAKE_BOOST * baseBrake, 0.95 * std::max(mu, BRAKE_MIN_MU) * 9.81); }
    // a leaned bike's cornering ABS: only the grip the lean leaves (gripBrake again when upright)
    void capBrakes(double decel) { sim.drive.P.brakeDecel = std::min(gripBrake, decel); }

    // the tyres' cornering drag (scrub while turning, much more while sliding), handed to the
    // simulation as the equivalent uphill grade so it acts through its own integrator
    void setCorneringDrag(double decel) { sim.drive.grade = decel / 9.81; }

    // a crash in Free Ride: the car loses most of its speed (the clutch slips and the box picks a gear)
    void knock(double keep) { sim.drive.v *= keep; }
    // a collision's impulse sets the road speed outright (it can push the car along, too)
    void setSpeed(double v) { sim.drive.v = std::max(0.0, v); }
};

}  // namespace tr
