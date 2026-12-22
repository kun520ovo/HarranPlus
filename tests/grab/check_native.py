"""Read the shipped PAK chance and test original new-grab eligibility bytes."""
from pathlib import Path
import argparse,hashlib,json,subprocess,unittest,xml.etree.ElementTree as ET,zipfile
parser=argparse.ArgumentParser()
for name in ['game','pak','host','report']:parser.add_argument('--'+name,type=Path,required=True)
args=parser.parse_args()
digest=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
assert digest(args.game)=='59f4399ca570ca490607d6873bff6678d8e4d65054987ec74a726200a36a39aa'
with zipfile.ZipFile(args.pak) as z:
 root=ET.fromstring('<resource>'+z.read('data/skills/default_levels.xml').decode('utf-8-sig')+'</resource>')
 values=[n.attrib['v'] for n in root.iter('prop') if n.attrib['n']=='EnemyGrabChance']
 assert len(values)==1 and float(values[0])==0.5
command=[str(args.host.resolve()),str(args.game.resolve()),values[0]]
observed={}
class NativeGrabTests(unittest.TestCase):
 def test_shipped_chance_with_original_gate(self):
  run=subprocess.run(command,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,timeout=30,creationflags=subprocess.CREATE_NO_WINDOW)
  output=run.stdout.decode('utf-8','replace');observed.update(exit_code=run.returncode,output=output)
  print(output,end='')
  self.assertEqual(run.returncode,0,output)
  self.assertIn('PASS native grab checks=28 ',output)
  self.assertEqual(output.count('old_allowed=4096 new_allowed=2048 sample_count=4096 chance=0.50'),2,output)
result=unittest.TextTestRunner(verbosity=2).run(unittest.defaultTestLoader.loadTestsFromTestCase(NativeGrabTests))
ok=result.wasSuccessful()
report={'status':'passed' if ok else 'failed','command':command,**observed,
 'chance':float(values[0]),'pak_sha256':digest(args.pak),'game_sha256':digest(args.game),'host_sha256':digest(args.host),
 'game_started':False,'scope':'Original inactive/new-grab gate, RNG and skill reader bytes in private fixture. Equal uniform sample grid, not live encounter statistics. Other AI selection and special bypasses not simulated.'}
args.report.write_text(json.dumps(report,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
raise SystemExit(0 if ok else 1)
