"""Test exact native regeneration code using values read from the built PAK."""
from pathlib import Path
import argparse,hashlib,json,subprocess,unittest,xml.etree.ElementTree as ET,zipfile

def main():
    parser=argparse.ArgumentParser()
    for name in ['game','pak','host','report']:parser.add_argument('--'+name,type=Path,required=True)
    args=parser.parse_args()
    assert hashlib.sha256(args.game.read_bytes()).hexdigest()=='59f4399ca570ca490607d6873bff6678d8e4d65054987ec74a726200a36a39aa'
    with zipfile.ZipFile(args.pak) as z:
        text=z.read('data/skills/default_levels.xml').decode('utf-8-sig')
        tree=ET.fromstring('<resource>'+text+'</resource>')
        props={node.attrib['n']:node.attrib['v'] for node in tree.iter('prop')}
    values=[props[key] for key in ['HealthRegenerationDelay','HealthRegenerationMaxLevel',
                                  'HealthRegenerationTimeToMax','HealthRegenerationTimeToMaxMul']]
    assert list(map(float,values))==[-1,-1,5,1] and float(props['HealthPerSecond'])==0
    runs=[]
    class NativeRegenTests(unittest.TestCase):
        def execute(self,name,delay,control_time=None):
            command=[str(args.host.resolve()),str(args.game.resolve()),delay,values[1],control_time or values[2],values[3],'1']
            p=subprocess.run(command,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,timeout=30,
                             creationflags=subprocess.CREATE_NO_WINDOW)
            output=p.stdout.decode('utf-8','replace')
            runs.append({'case':name,'command':command,'exit_code':p.returncode,'output':output})
            self.assertEqual(p.returncode,0,output)
            self.assertIn('PASS native regeneration',output)
            expected='every_frame_reset_heals='+('1' if delay=='-1' else '0')
            self.assertIn(expected,output)
            effective_time=control_time or values[2]
            self.assertIn('rate='+('0.10' if effective_time=='10' else '0.20' if effective_time=='5' else '0.15'),output)
            print(output,end='')
        def test_previous_ten_percent(self):self.execute('previous-ten-percent','-1','10')
        def test_previous_fifteen_percent(self):self.execute('previous-fifteen-percent','-1','6.66666667')
        def test_old_one_second(self):self.execute('old-one-second','1')
        def test_zero_delay_control(self):self.execute('zero-delay-control','0')
        def test_built_immediate(self):self.execute('built-immediate',values[0])
    result=unittest.TextTestRunner(verbosity=2).run(unittest.defaultTestLoader.loadTestsFromTestCase(NativeRegenTests))
    report={'status':'passed' if result.wasSuccessful() else 'failed','pak_sha256':hashlib.sha256(args.pak.read_bytes()).hexdigest(),
            'game_sha256':hashlib.sha256(args.game.read_bytes()).hexdigest(),
            'host_sha256':hashlib.sha256(args.host.read_bytes()).hexdigest(),
            'resource_values':dict(zip(['delay','cap','time','time_multiplier'],map(float,values))),
            'health_per_second':0,'ordinary_max_hp_fraction_per_second':0.20,'runs':runs,'game_started':False,
            'scope':'Exact original regeneration and reader bytes in private memory; dependency functions and player state are fixtures. Previous 10/15-percent and old/zero delays are controls; new 20-percent values come from the built PAK (2.0s non-resetting delay enforced by runtime hook).'}
    args.report.write_text(json.dumps(report,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
    return 0 if result.wasSuccessful() else 1

if __name__=='__main__':raise SystemExit(main())
