"""Laser counter transients. Release offsets match PlayLaserReturn's real-time hit stop."""
from pathlib import Path
import math
import random
import wave
from array import array

root = Path(__file__).resolve().parents[1] / 'SourceArt/Audio/SFX/Laser'
root.mkdir(parents=True, exist_ok=True)
rate = 48000
sin, exp, tau = math.sin, math.exp, math.tau

for name, delay, weight in [('LaserReturn', .05, .62), ('LaserReturnPerfect', .09, 1.)]:
    rng = random.Random(51)
    samples = []
    low = air = 0.
    for i in range(int(rate * (.66 + delay))):
        t = i / rate
        noise = rng.uniform(-1, 1)
        low += .049 * (noise - low)
        air += .33 * (noise - air)
        # Bat contact, rising coil, then a fast downward arc and capacitor discharge.
        y = (.61*sin(tau*(99*t + 2.6*(1-exp(-t*85)))) + .33*air) * exp(-t*65)
        f = min(t/delay, 1.)
        y += (.26*sin(tau*(390*t+890*t*f*f/3)) + .09*air) * f**1.5 * min(1.,max(0.,(delay-t)*250))
        x = t-delay
        if x >= 0:
            pop = sin(tau*(68*x + 2.8*(1-exp(-x*78))))
            snap = sin(tau*(310*x + 23*(1-exp(-x*58))) + .38*sin(5100*x))
            y += min(1.,x*1200)*(
                weight*.83*pop*exp(-x*22) + .26*snap*exp(-x*32)
                + (low*1.85+air*.51)*exp(-x*11)
                + (noise-air)*(.13+.1*sin(550*x))*exp(-x*22)*weight)
            y += weight*.082*sin(tau*(860*x+27*(1-exp(-x*42))))*exp(-x*10)*min(x*600.,1.)
            for echo in [.031, .063, .115, .13, .205, .22, .274]:
                if x>echo:
                    y += weight*.32*(noise-air)*exp(-(x-echo)*160-echo*4)
        samples.append(math.tanh(y*1.36)*min(1.,t*1500))
    with wave.open(str(root/(name+'.wav')), 'wb') as out:
        out.setparams((1, 2, rate, 0, 'NONE', ''))
        out.writeframes(array('h', (int(v*29300) for v in samples)).tobytes())
