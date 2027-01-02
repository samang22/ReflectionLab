"""Render body and direct bat impacts. 48 kHz mono, one voice per contact."""
from pathlib import Path
import wave

import numpy as np

RATE = 48000
TIME = np.arange(round(RATE * .315)) / RATE
OUT = Path(__file__).resolve().parents[1] / "SourceArt/Audio/SFX"
OUT.mkdir(parents=True, exist_ok=True)


def render(index):
    rng = np.random.default_rng(2128 + index)
    tune = (1., .918, 1.083)[index]

    def pulse(at, decay, rise=.00024):
        t = np.maximum(TIME - at, 0.)
        return np.exp(-t / decay) * (1. - np.exp(-t / rise))

    def resonances(at, partials):
        return sum(gain * pulse(at, decay) * np.sin(
            2 * np.pi * freq * tune * (TIME - at) + rng.uniform(-.9, .9))
            for freq, gain, decay in partials)

    def grain(length):
        data = rng.normal(size=len(TIME))
        return np.convolve(data, np.ones(length) / np.sqrt(length), mode='same')

    # Weight of the blow. The pitch collapses before the loose joint strikes its stop.
    phase = 2*np.pi*tune*(72*TIME + 2.85*(1.-np.exp(-TIME/.013)))
    body = (.95*np.sin(phase) + .24*np.sin(phase * 1.98)) * pulse(0., .055, .0012)
    shell = resonances(.0004, [(288,.49,.031),(476,.52,.022),(794,.41,.012),
                                  (1314,.32,.009),(1811,.23,.006)])
    shell += .44*grain(6)*pulse(.0001,.006) + .28*grain(32)*pulse(.001,.018)
    # Two differently weighted hard stops, with slightly uneven play in the mechanism.
    joint = 0.
    for at, amp in [(.048 + index*.002, 1.), (.086 - index*.003, .43)]:
        joint += amp * (resonances(at, [(535,.24,.022),(1081,.14,.035),
                        (1610,.12,.022),(2521,.12,.031),(3817,.07,.026)])
                        + .25*grain(3)*pulse(at,.004))
    arc = np.zeros_like(TIME)
    noise = np.diff(grain(3), prepend=0.)
    for at in rng.uniform(.014, .079, 9):
        arc += .12 * noise * pulse(at, rng.uniform(.0008,.003))
    mix = np.tanh(.96 * (body + shell + joint + arc))
    mix *= np.minimum(1., (.315 - TIME) / .028)
    return .83 * mix / np.max(np.abs(mix))


def render_bat(index, *, boss=False, reactor=False):
    rng = np.random.default_rng((8321 if boss else 6751) + index)
    tune = (1., .945, 1.065)[index]
    duration = .19 if reactor else .235 if boss else .185
    t = TIME[:round(RATE * duration)]

    def strike(at, decay, rise=.00018):
        dt = np.maximum(t - at, 0.)
        return np.exp(-dt / decay) * (1. - np.exp(-dt / rise))

    def ring(freq, decay, at=0.):
        return np.sin(2 * np.pi * freq * tune * (t - at)) * strike(at, decay)

    # A short hollow knock, then the snap of the hard outer shell.
    phase = 2 * np.pi * tune * (143*t + 1.85*(1. - np.exp(-t/.008)))
    knock = .72*np.sin(phase)*strike(0., .025, .00065) + .42*ring(394, .023)
    crack = .57*ring(745, .014) + .43*ring(1184, .016) + .25*ring(2180, .009)
    noise = np.convolve(rng.normal(size=len(t)), [.24, .5, .62, .5, .24], mode='same')
    crack += .6*noise*strike(.0003, .004) + .23*noise*strike(.003, .011)
    # One quick joint click and a light bat ring instead of a second heavy thud.
    stop = (.019, .016, .022)[index]
    snap = (.37*ring(920, .011, stop) + .24*ring(1720, .012, stop)
            + .33*noise*strike(stop, .003))
    ping = .14*ring(1480, .038, .001) + .078*ring(3390, .027, .002)
    if reactor:
        # A hard bat crack over the reactor's thin front plate. Keep the low knock short.
        knock = .54*np.sin(phase)*strike(0., .016, .0004) + .32*ring(484, .014)
        edge = np.diff(noise, prepend=0.)
        crack += .89*edge*strike(.0001, .004) + .46*ring(2620, .006)
        latch = (.012, .014, .011)[index]
        snap = (.45*ring(1090, .013, latch) + .39*ring(2470, .012, latch)
                + .54*edge*strike(latch, .004))
        ping = (.30*ring(1580, .032, .0008) + .22*ring(3030, .023, .001)
                + .12*ring(4380, .016, .002))
    elif boss:
        # The bat still cracks at contact. The heavy housing flexes a few ms later.
        dt = np.maximum(t - .002, 0.)
        flex = 2 * np.pi * tune * (94*dt + 1.65*(1. - np.exp(-dt/.012)))
        knock = ((.78, .95, .85)[index]*np.sin(flex)*strike(.002, .043, .002)
                 + .41*ring(209, .031, .003) + .37*ring(483, .019))
        # A tight metallic latch on the same beat, with no long ringing tail.
        snap += .31*ring(672, .022, stop) + .23*ring(2305, .014, stop)
        ping += .28*ring(1860, .035, .0006) + .13*ring(3740, .015)
        crack += .35*ring(2830, .007) + .48*np.diff(noise, prepend=0.)*strike(0., .007)
    mix = np.tanh(1.15 * (knock + crack + snap + ping))
    mix *= np.minimum(1., (duration - t) / .022)
    return .87 * mix / np.max(np.abs(mix))


if __name__ == "__main__":
    for prefix, renderer in [('SFX_DummyImpact', render), ('SFX_DummyBat', render_bat),
                             ('SFX_BossBat', lambda i: render_bat(i, boss=True)),
                             ('SFX_ReactorBat', lambda i: render_bat(i, reactor=True))]:
        for i in range(3):
            path = OUT / f"{prefix}_{i+1:02}.wav"
            with wave.open(str(path), "wb") as wav:
                wav.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
                wav.writeframes((renderer(i)*32767).astype("<i2").tobytes())
            print(path)
