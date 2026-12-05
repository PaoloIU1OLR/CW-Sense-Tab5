#include <cstdio>
#include <cstring>
#include <string>
#include "cw_brain.h"
#include "qso_demo.h"
int run(float hzB, float ampB, float noise, unsigned seed){
  qsodemo::QsoDemo demo; demo.v[1].hz=hzB; demo.v[1].amp=ampB; demo.noiseAmp=noise; demo.start(); demo.syn.rnd=seed;
  cwdec::Decoder dec; dec.begin(8000,700,20); dec.setToneMode(2); dec.setSens(5);
  brain::Brain b; b.setMyCall("IU1OLR");
  int16_t buf[80]; uint32_t s=0; std::string raw;
  while((demo.active()||s<8000u*5) && s<8000u*400){ demo.render(buf,80); dec.process(buf,80); s+=80; cwdec::Decoder::Ev e; while(dec.readEv(e)){b.feed(e,s/8); raw+=e.s;} b.tick(s/8,dec.silenceMs(),dec.wordGapMs()); if(!demo.active()) {memset(buf,0,sizeof buf);} }
  for(int i=0;i<400;i++){memset(buf,0,sizeof buf);dec.process(buf,80);s+=80;cwdec::Decoder::Ev e;while(dec.readEv(e)){b.feed(e,s/8);raw+=e.s;}b.tick(s/8,dec.silenceMs(),dec.wordGapMs());}
  printf("\n### toneB %.0f ampB %.0f noise %.0f\nRAW: %s\n",hzB,ampB,noise,raw.c_str());
  int ok=0;
  for(int i=0;i<b.count;i++){brain::Msg&g=b.at(i); if(g.divider)continue; printf("[%s %3d%%] ",g.side==0?"SX":g.side==1?"DX":"??",g.conf); for(int j=0;j<g.nw;j++)printf("%s ",g.w[j].t); printf("\n");}
  for(int k=0;k<2;k++)printf("  st%d call %s name %s qth %s rst %s ref %s\n",k,b.st[k].call.v,b.st[k].name.v,b.st[k].qth.v,b.st[k].rst.v,b.st[k].ref.v);
  return ok;
}
int main(){ run(760,2600,1700,1); run(665,6500,1700,2); run(700,1800,2600,3); run(650,7000,1700,4); }
