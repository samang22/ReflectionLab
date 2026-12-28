"""Render three original dummy impacts. 48 kHz mono, one voice per contact."""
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


if __name__ == "__main__":
    for i in range(3):
        path = OUT / f"SFX_DummyImpact_{i+1:02}.wav"
        with wave.open(str(path), "wb") as wav:
            wav.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
            wav.writeframes((render(i)*32767).astype("<i2").tobytes())
        print(path)
