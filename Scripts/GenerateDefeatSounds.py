"""Deterministic 48 kHz mono source for the two enemy finish cues."""
from pathlib import Path
import wave

import numpy as np

RATE = 48000
OUT = Path(__file__).resolve().parents[1] / "SourceArt/Audio/SFX"


def render(overload):
    rng = np.random.default_rng(91237 if overload else 83537)
    duration = .56 if overload else .31
    t = np.arange(round(RATE * duration)) / RATE

    def env(at, decay, rise=.00025):
        x = np.maximum(t - at, 0.)
        return np.exp(-x / decay) * (1. - np.exp(-x / rise))

    def sweep(at, start, end, fall):
        x = np.maximum(t - at, 0.)
        phase = end * x + (start - end) * fall * (1. - np.exp(-x / fall))
        return np.sin(2. * np.pi * phase)

    def grain(width):
        return np.convolve(rng.normal(size=t.size), np.ones(width) / np.sqrt(width), mode='same')

    mid = grain(8) - .58 * grain(28)
    bright = np.diff(grain(2), prepend=0.)
    if not overload:
        # The weapon supplies the initial impact. Leave its attack clear, then unlock the joints.
        mix = (.58 * mid + .88 * sweep(.033, 620, 161, .011)) * env(.033, .032)
        mix += .45 * sweep(.043, 2400, 365, .029) * env(.043, .046, .006)
        mix += .25 * grain(4) * env(.047, .06, .009)
        joints = [(.032, .94), (.055, .75), (.091, .61), (.134, .41), (.191, .18)]
    else:
        # A coil contracts, then releases into a low pressure pulse and tearing electrical arcs.
        mix = .58 * sweep(.0, 325, 2770, .048) * env(0., .063, .014)
        mix += .32 * mid * env(.002, .046, .016)
        impact = .059
        bass = sweep(impact, 310, 58, .020)
        mix += (1.7 * bass + .57 * sweep(impact, 542, 115, .025)) * env(impact, .103, .001)
        mix += .85 * mid * env(impact, .048) + .53 * grain(39) * env(impact, .091, .007)
        for d in (.0, .006, .014):
            mix += .34 * sweep(impact+d, 1830 + 23000*d, 171, .047) * env(impact+d, .073)
        mix += .41 * grain(5) * env(.105, .107, .016)
        joints = [(.058, .94), (.083, .78), (.123, .76), (.178, .56), (.255, .39), (.327, .21)]

    for at, weight in joints:
        k = rng.uniform(.79, 1.19)
        clang = sum(amp * np.sin(2*np.pi*hz*k*(t-at)) * env(at, tail)
                    for amp, hz, tail in [(.63, 565, .018), (.39, 1280, .028),
                                          (.32, 2162, .019), (.18, 3460, .024)])
        mix += weight * (clang + (.46 * mid + .41 * bright) * env(at, .005))
    for at in rng.uniform(.066, duration * .73, 21 if overload else 11):
        mix += (.57 if overload else .32) * bright * env(at, rng.uniform(.001, .0035))

    mix = np.tanh(mix * (1.06 if overload else 1.22))
    mix *= np.minimum(1., (duration - t) / .032)
    return .9 * mix / np.max(np.abs(mix))


if __name__ == "__main__":
    OUT.mkdir(parents=True, exist_ok=True)
    for filename, overload in [('SFX_DummyDefeat', False), ('SFX_OverloadDefeat', True)]:
        with wave.open(str(OUT / (filename + '.wav')), 'wb') as wav:
            wav.setparams((1, 2, RATE, 0, 'NONE', 'not compressed'))
            wav.writeframes((render(overload) * 32767).astype('<i2').tobytes())
