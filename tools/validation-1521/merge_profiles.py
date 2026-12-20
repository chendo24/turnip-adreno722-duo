#!/usr/bin/env python3
"""Retain the public gameplay corpus for unchanged CFGs. Refresh new or modified functions with measured execution counts."""
from pathlib import Path
import tempfile, subprocess, argparse, statistics, re, hashlib, collections
def parse(src):
 lines=[s.rstrip() for s in src.read_text().splitlines() if not s.startswith('#')]
 assert lines[0]==':ir',lines[:2]
 table={}
 for block in re.split('\n\n+', '\n'.join(lines[1:]).strip()):
  name,h,num,*vals=block.splitlines()
  cnt=[int(v) for v in vals[:int(num)]]
  extra=vals[int(num):]
  assert name not in table and len(cnt)==int(num),(name,h)
  table[name]=(h,cnt,extra)
 return table
def write(dst,records):
 out=[':ir']
 for key,(h,cnts,extra) in sorted(records.items()):
  out.extend([key,h,str(len(cnts)),*map(str,cnts),*extra,''])
 dst.write_text('\n'.join(out)+'\n',encoding='utf-8')
def scale_record(record,factor):
 h,cnt,extra=record
 def scale(n):return max(1,round(n*factor)) if n else 0
 values=[]
 for v in extra:
  if ':' in v:
   target,weight=v.rsplit(':',1)
   v=target+':'+str(scale(int(weight)))
  values.append(v)
 return h,list(map(scale,cnt)),values
def ratio(base,t):
 pairs=[max(base[k][1])/max(c) for k,(h,c,_) in t.items() if k in base and base[k][0]==h and max(c)>=1000 and max(base[k][1])>=1000]
 assert len(pairs)>=8,len(pairs)
 return statistics.median(pairs),len(pairs)
def main():
 ap=argparse.ArgumentParser()
 ap.add_argument('--profdata',default='llvm-profdata')
 ap.add_argument('--base',required=True,type=Path)
 ap.add_argument('--device',required=True,type=Path,nargs='+')
 ap.add_argument('--live',type=Path,nargs='*')
 ap.add_argument('--out',required=True,type=Path)
 opt=ap.parse_args()
 def run(dst,*args):
  result=subprocess.run([opt.profdata,'merge','-o',dst,*args],text=True,capture_output=True,check=True)
  if result.stderr:raise RuntimeError(result.stderr[:800])
 with tempfile.TemporaryDirectory() as d:
  def records(name,files):
   txt=Path(d)/(name+'.txt')
   run(txt,'--text',*sorted(files))
   return parse(txt)
  base=records('base',[opt.base]);gpu=records('device',opt.device)
  live=records('live',opt.live) if opt.live else {}
  target=dict(base)
  gs,gn=ratio(base,gpu)
  ls,ln=ratio(base,live) if live else (0,0)
  counts=collections.Counter()
  print('Profiles',len(base),len(gpu),len(live),'device',gs,gn,'live',ls,ln)
  for key,(h,cnts,extra) in gpu.items():
   if key in base and base[key][0]==h:
    counts['same']+=1
    continue
   updated=key in base
   if key in live and live[key][0]==h and max(live[key][1])>=32:
    source=live[key];factor=ls;label='live'
   else:
    source=gpu[key];factor=gs;label='device'
   if not max(source[1]) and updated and max(base[key][1]):
    counts['cold-omitted']+=1
    del target[key]
    continue
   if updated and max(base[key][1])>=1000 and max(source[1])>=128:
    factor=max(base[key][1])/max(source[1])
   counts[('update:' if updated else 'add:')+label]+=1
   target[key]=scale_record(source,factor)
   if 'tu_' in key and max(source[1])>=100:print(label,key[-85:],max(source[1]),'->',max(target[key][1]))
  print('Counts',dict(counts),'total',len(target))
  txt=Path(d)/'updated.txt'
  write(txt,target)
  run(opt.out,txt)
  rebuilt=records('rebuilt',[opt.out])
  assert len(rebuilt)==len(target)
  assert all(rebuilt[k][:2]==v[:2]for k,v in target.items())
  print(opt.out,hashlib.sha256(opt.out.read_bytes()).hexdigest())
if __name__=='__main__':main()
