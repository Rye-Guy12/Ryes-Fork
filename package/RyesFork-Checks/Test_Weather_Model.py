"""CPU reference regression for shader revision 2 (not an HLSL compiler)."""
import math
import unittest
from pathlib import Path

SPACING=110000.0

def sat(x): return min(1.0,max(0.0,x))
def smooth(a,b,x):
    t=sat((x-a)/(b-a)); return t*t*(3-2*t)
def frac(x): return x-math.floor(x)
def phase(x,y,travel):
    cross=-.6*x+.8*y
    bend=.14*math.sin(cross/24500)+.035*math.sin(cross/7100)
    return frac(frac((.8*x+.6*y)/SPACING)-frac(travel/SPACING)+bend+.5)-.5
def rain(p): return smooth(-.34,-.12,p)*(1-smooth(.17,.29,p))
def film(p): return sat(max(rain(p),.84*smooth(-.49,-.30,p)*(1-smooth(-.14,.04,p))))
def state(x,y,travel,enabled=True,outdoors=True):
    if not (enabled and outdoors): return 1.,1.
    p=phase(x,y,travel);return rain(p),film(p)
def retention(w,temp): return w+w*(1-w)*(.9-1.5*smooth(-3,15,temp))
def curtain(p,z,raining,enabled=True,outdoors=True):
    return .000019*sat(raining)*rain(p)*(1-smooth(18000,37000,z)) if enabled and outdoors else 0.

class WeatherTests(unittest.TestCase):
    def test_range_and_wake(self):
        for i in range(10001):
            p=i/10000-.5
            self.assertTrue(0<=rain(p)<=film(p)<=1)
        self.assertEqual(rain(-.40),0)
        self.assertGreater(film(-.40),.2)
        self.assertEqual(film(.40),0)
        self.assertEqual(rain(0),1)
    def test_periodic_seam(self):
        for f in (rain,film):
            self.assertEqual(f(-.5),f(.5))
            self.assertEqual(f(-.49999),f(.49999))
    def test_motion_and_wrap(self):
        for x,y in [(0,0),(14000,81000),(-40000,32000)]:
            for t in [0,17000,12345678]:
                self.assertAlmostEqual(phase(x,y,t),phase(x,y,t+SPACING),places=8)
                # Translating along the wind and advancing travel equally preserves phase.
                self.assertAlmostEqual(phase(x,y,t),phase(x+800,y+600,t+1000),places=8)
    def test_stationary_observer(self):
        self.assertEqual(rain(phase(0,0,0)),1)
        self.assertEqual(rain(phase(0,0,.40*SPACING)),0)
        self.assertGreater(film(phase(0,0,.40*SPACING)),0)
    def test_disabled_and_indoor(self):
        for enabled,outdoors in [(False,True),(True,False),(False,False)]:
            self.assertEqual(state(10000,40000,0,enabled,outdoors),(1,1))
            self.assertEqual(curtain(0,0,1,enabled,outdoors),0)
    def test_temperature(self):
        for temp in [-80,-3,0,15,60]:
            self.assertEqual(retention(0,temp),0)
            self.assertEqual(retention(1,temp),1)
            for i in range(101): self.assertTrue(0<=retention(i/100,temp)<=1)
        self.assertGreater(retention(.5,-15),retention(.5,15))
    def test_curtain(self):
        self.assertEqual(curtain(0,0,0),0)
        self.assertEqual(curtain(.4,0,1),0)
        self.assertEqual(curtain(0,37000,1),0)
        self.assertGreater(curtain(0,18000,1),curtain(0,27000,1))
    def test_native_contract(self):
        root=Path(__file__).resolve().parents[1]
        shader=(root/'Shaders/RyesFork/Weather.hlsli').read_text()
        for token in ['FrontSpacing = 110000.0','WeatherFlags & 1u','WeatherFlags & 2u','FrontTravel','SeaLevelTemperatureC','smoothstep(-0.34, -0.12, phase)','smoothstep(0.17, 0.29, phase)','smoothstep(-0.49, -0.30, phase)','smoothstep(-0.14, 0.04, phase)']:
            self.assertIn(token,shader)
        # The source tree keeps each feature in its own directory. MO2 sees their merged contents.
        shaders = root / 'Shaders'
        source = root.parent / 'features'
        source_tree = (root.parent / 'src/Features/RyesForkWeather.h').is_file() and source.is_dir()
        for name in ('PostProcessing', 'Effects11', 'LinearLighting', 'PhysicalSky', 'SkySync', 'RyesForkWeather'):
            with self.subTest(feature=name):
                if source_tree:
                    self.assertTrue(any(source.glob(f'*/Shaders/Features/{name}.ini')))
                else:
                    self.assertTrue((shaders / 'Features' / (name + '.ini')).is_file())
        shared = (shaders / 'Common/SharedData.hlsli').read_text()
        self.assertIn('#define RYES_FORK_NATIVE_WEATHER', shared)
        wetness = shared.split('struct WetnessEffectsSettings', 1)[1].split('};', 1)[0]
        self.assertIn('float WallRainTrailLength; uint WeatherFlags; float FrontTravel; '
                      'float SeaLevelTemperatureC; float4 LoadedArea;', ' '.join(wetness.split()))
        particle = (shaders / 'Particle.hlsl').read_text()
        self.assertIn('RyesForkWeather::RainCoverage', particle)
        self.assertIn('input.RaindropData.z *= coverage;', particle)

if __name__=='__main__': unittest.main(verbosity=2)
