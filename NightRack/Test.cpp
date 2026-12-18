#include "Rack.cpp"
#include <iostream>
using namespace night;
void check(bool ok){if(!ok)throw std::runtime_error("check failed");}
int main(){
 ScopedJuceInitialiser_GUI gui;
 Rack r;MidiBuffer midi;
 auto set=[&](int i,float x){auto p=r.tree.getParameter(i<20?controls[i].id:switches[i-20]);p->setValueNotifyingHost(p->convertTo0to1(x));};
 for(int nc:{1,2}){
  auto buses=r.getBusesLayout();buses.inputBuses.getReference(0)=buses.outputBuses.getReference(0)=AudioChannelSet::canonicalChannelSet(nc);check(r.setBusesLayout(buses));
  for(int rate:{44100,48000,96000}){
   AudioBuffer<float> b(nc,513);
   r.preset(2);for(int i=20;i<25;i++)set(i,0);
   r.prepareToPlay(rate,64);b.clear();b.setSample(0,0,.5f);r.processBlock(b,midi);
   for(int i=0;i<513;i++)check(std::abs(b.getSample(0,i)-(i==r.getLatencySamples()?.5f:0))<1e-6);
   for(int k=0;k<3;k++){
    r.preset(k);r.prepareToPlay(rate,64);
    for(int j=0;j<80;j++){
     for(int i=0;i<513;i++)for(int c=0;c<nc;c++)b.setSample(c,i,.55f*std::sin((j*513+i)*1240./rate));
     r.processBlock(b,midi);
     for(int i=0;i<513;i++)check(std::isfinite(b.getSample(0,i))&&std::abs(b.getSample(0,i))<2&&(nc==1||b.getSample(0,i)==b.getSample(1,i)));
    }
    if(k<2)check(r.meters[0]>0&&r.meters[1]>0);
    std::cout<<nc<<" "<<rate<<" "<<programs[k]<<" FET "<<r.meters[0]<<" optical "<<r.meters[1]<<" peak "<<r.meters[2]<<std::endl;
   }
  }
 }
 // Measure the isolated capsule profiles against a steady sine.
 r.preset(2);for(int i=21;i<25;i++)set(i,0);set(1,100);
 for(int profile=0;profile<3;profile++)for(int hz:{175,480,3100,12000}){
  set(0,profile);r.prepareToPlay(48000,256);AudioBuffer<float> tone(2,48000);tone.clear();
  for(int i=0;i<48000;i++)tone.setSample(0,i,.1f*std::sin(2*MathConstants<double>::pi*i*hz/48000));
  r.processBlock(tone,midi);
  float db=Decibels::gainToDecibels(tone.getRMSLevel(0,24000,24000)*14.1421356f);
  std::cout<<"profile "<<profile<<" Hz "<<hz<<" dB "<<db<<std::endl;
  if(profile==1&&hz==175)check(db>1.8f);
  if(profile==2&&hz==12000)check(db>1.6f);
  if(profile==0&&hz==3100)check(db>1.f);
 }
 r.preset(1);MemoryBlock saved;r.getStateInformation(saved);r.preset(0);r.setStateInformation(saved.getData(),int(saved.getSize()));
 for(int i=0;i<20;i++)check(std::abs(r.read(i)-sounds[1][i])<.01f);
#ifdef RENDER
 std::unique_ptr<AudioProcessorEditor> ed(r.createEditor());
 File file=File::getCurrentWorkingDirectory().getChildFile("NightRack.png");file.deleteFile();FileOutputStream stream(file);
 check(PNGImageFormat().writeImageToStream(ed->createComponentSnapshot(ed->getLocalBounds()),stream));
#endif
}
