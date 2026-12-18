#include <juce_audio_utils/juce_audio_utils.h>
#include "VelvetDSP.h"
namespace night {
using namespace juce;
using State=AudioProcessorValueTreeState;
struct Control {const char* id; const char* label; float lo,hi,step; const char* unit;};
constexpr Control controls[]={
 {"profile","Capsule",0,2,1,""},{"amount","Imprint",0,100,1,"%"},{"near","Proximity",-5,5,.1," dB"},{"in","Input",-18,18,.1," dB"},
 {"drive","Drive",0,100,1,"%"},{"body","Body",-6,6,.1," dB"},{"air","Air",-6,6,.1," dB"},{"cut","Low cut",0,5,1,""},
 {"push","Input",-12,20,.1," dB"},{"ratio","Ratio",0,3,1,""},{"attack","Attack",20,800,10," us"},{"release","Release",50,1200,10," ms"},
 {"peak","Reduction",0,100,1,"%"},{"limit","Curve",0,1,1,""},{"makeup","Gain",-6,15,.1," dB"},{"blend","Blend",0,100,1,"%"},
 {"time","Echo",55,600,1," ms"},{"repeat","Feedback",0,65,1,"%"},{"send","Space",0,40,1,"%"},{"out","Output",-24,12,.1," dB"}};
constexpr const char* names[]={"Capsule","Velvet","Cobalt","Honey","Dusk"};
constexpr const char* switches[]={"micOn","velvetOn","fetOn","optoOn","echoOn"};
constexpr const char* programs[]={"After Hours","Front Row","Dry Booth"};
using Values=std::array<float,20>;
constexpr Values sounds[]={
 {1,72,1,0, 42,1.4f,-1,2, 4,0,550,160, 49,0,4,85, 330,32,18,-2},
 {2,66,-1,0, 28,.4f,1.2f,2, 6,1,220,80, 42,0,4,90, 108,12,8,-2},
 {0,65,0,0, 18,0,0,1, 0,0,800,250, 30,0,1,75, 220,20,0,0}};
StringArray options(int i){
 switch(i){case 0:return {"Ivory 251","Bronze 47","Glass 800"};case 7:return {"Off","50 Hz","80 Hz","120 Hz","160 Hz","240 Hz"};
 case 9:return {"4 : 1","8 : 1","12 : 1","20 : 1"};case 13:return {"Compress","Limit"};default:return {};}
}
State::ParameterLayout layout(){
 State::ParameterLayout l;
 for(int i=0;i<20;i++){
  auto c=controls[i]; ParameterID id(c.id,1);
  if(options(i).size())l.add(std::make_unique<AudioParameterChoice>(id,c.label,options(i),int(sounds[0][i])));
  else l.add(std::make_unique<AudioParameterFloat>(id,c.label,NormalisableRange<float>(c.lo,c.hi,c.step),sounds[0][i],AudioParameterFloatAttributes().withLabel(c.unit)));
 }
 for(int i=0;i<5;i++)l.add(std::make_unique<AudioParameterBool>(ParameterID(switches[i],1),String(names[i])+" enabled",true));
 return l;
}
using BQ=velvet::dsp::detail::Biquad;
using velvet::dsp::detail::gain;
struct Channel {
 BQ thump,echoLP,echoHP,band[3][3];
 std::vector<float> delay;
 void prepare(double sr){
  *this=Channel{};
  delay.resize(size_t(sr*.65)+4);
  using C=dsp::IIR::ArrayCoefficients<double>;
  auto hz=[&](double x){return std::min(x,sr*.43);};
  thump.set(C::makeBandPass(sr,hz(160),.85));
  echoLP.set(C::makeLowPass(sr,hz(3900))); echoHP.set(C::makeHighPass(sr,hz(250)));
  // Original listening targets, not manufacturer measurements.
  constexpr float shape[][6]={{185,.8,3100,1.3,10200,2.1},{175,2.6,470,-1.4,7800,-1.6},{280,-1.3,4800,1.8,9800,2.7}};
  for(int i=0;i<3;i++){
   auto a=shape[i];band[i][0].set(C::makePeakFilter(sr,hz(a[0]),.85,gain(a[1])));
   band[i][1].set(C::makePeakFilter(sr,hz(a[2]),1.1,gain(a[3])));
   band[i][2].set(C::makeHighShelf(sr,hz(a[4]),.7,gain(a[5])));
  }
 }
};
class Rack final:public AudioProcessor{
public:
 State tree{*this,nullptr,"NightRack",layout()};
 std::atomic<float>* v[25]{};
 std::atomic<float> meters[3]{};
 Rack():AudioProcessor(BusesProperties().withInput("Input",AudioChannelSet::stereo(),true).withOutput("Output",AudioChannelSet::stereo(),true)){
  for(int i=0;i<25;i++)v[i]=tree.getRawParameterValue(i<20?controls[i].id:switches[i-20]);
  setLatencySamples(velvet::dsp::VelvetEngine::initialLatency());
 }
 const String getName()const override{return "NightRack";}
 bool acceptsMidi()const override{return false;} bool producesMidi()const override{return false;}
 double getTailLengthSeconds()const override{return 14;}
 bool isBusesLayoutSupported(const BusesLayout& b)const override{
  auto in=b.getMainInputChannelSet();return in==b.getMainOutputChannelSet()&&(in==AudioChannelSet::mono()||in==AudioChannelSet::stereo());
 }
 int getNumPrograms()override{return 1;}int getCurrentProgram()override{return 0;}
 void setCurrentProgram(int)override{}const String getProgramName(int)override{return "Session";}
 void changeProgramName(int,const String&)override{}
 void preset(int k){
  for(int i=0;i<25;i++){
   auto* p=tree.getParameter(i<20?controls[i].id:switches[i-20]);
   p->beginChangeGesture();p->setValueNotifyingHost(p->convertTo0to1(i<20?sounds[k][i]:1.f));p->endChangeGesture();
  }
 }
 void getStateInformation(MemoryBlock& b)override{copyXmlToBinary(*tree.copyState().createXml(),b);}
 void setStateInformation(const void* d,int n)override{
  if(auto x=getXmlFromBinary(d,n);x&&x->hasTagName("NightRack"))tree.replaceState(ValueTree::fromXml(*x));
 }
 bool hasEditor()const override{return true;}AudioProcessorEditor* createEditor()override;
 velvet::dsp::VelvetEngine velvetEngine;
 Channel ch[2];SmoothedValue<float> ramp[28];
 double rate=48000;size_t pos=0;float fet=0,fast=0,slow=0,power=0;
 float read(int i)const{return v[i]->load(std::memory_order_relaxed);}
 velvet::dsp::Parameters targets(bool init){
  for(int i=0;i<28;i++){
   float x=i<25?read(i):float(int(read(0))==i-25);
   if(i==2)x=gain(x)-1;
   if(i==3||i==14||i==19)x=gain(x);
   if(i==16)x*=rate*.001;
   if(init){ramp[i].reset(rate,i==16?.08:.015);ramp[i].setCurrentAndTargetValue(x);}
   else ramp[i].setTargetValue(x);
  }
  velvet::dsp::Parameters p;p.bypass=read(21)<.5;p.velvetDrive=read(4)*.01f;p.bodyDb=read(5);p.airDb=read(6);p.hpfIndex=int(read(7));return p;
 }
 void prepareToPlay(double sr,int n)override{
  rate=sr;pos=0;fet=fast=slow=power=0;
  for(auto& c:ch)c.prepare(sr);
  velvetEngine.prepare({sr,uint32(std::max(1,n)),uint32(getTotalNumInputChannels())},targets(true));
  setLatencySamples(velvetEngine.getLatencySamples());
 }
 void releaseResources()override{}
 void processBlock(AudioBuffer<float>& b,MidiBuffer&)override{
  ScopedNoDenormals guard;auto p=targets(false);const int nc=b.getNumChannels(),n=b.getNumSamples();
  if(!n||nc<1||nc>2)return;
  auto data=b.getArrayOfWritePointers();
  for(int j=0;j<n;j++){
   float w[3];for(int k=0;k<3;k++)w[k]=ramp[25+k].getNextValue();
   float wet=ramp[20].getNextValue(),amount=ramp[1].getNextValue()*.01f,prox=ramp[2].getNextValue(),in=ramp[3].getNextValue();
   for(int c=0;c<nc;c++){
    auto& s=ch[c];float raw=data[c][j],x=raw*in,voiced=0;
    for(int k=0;k<3;k++){float y=x;for(auto& f:s.band[k])y=f.tick(y);voiced+=y*w[k];}
    x+=amount*(voiced-x);x+=prox*s.thump.tick(x);data[c][j]=raw+wet*(x-raw);
   }
  }
  velvetEngine.process(b,p);
  auto coeff=[&](double ms){return float(-std::expm1(-1000/(ms*rate)));};
  const float at=coeff(read(10)*.001),rel=coeff(read(11)),detect=coeff(3),oa=coeff(10),fr=coeff(60),sa=coeff(370),sr=coeff(1700);
  constexpr float ratios[]={4,8,12,20};float slope=1-1/ratios[std::clamp(int(read(9)),0,3)];
  float maxF=0,maxO=0,peak=0;
  for(int j=0;j<n;j++){
   float a=0;for(int c=0;c<nc;c++)a=std::max(a,std::abs(data[c][j]));
   // Input drive shifts a fixed detector threshold. Inverse output trim is linked.
   float over=Decibels::gainToDecibels(a)+ramp[8].getNextValue()+14;
   float req=slope*std::max(0.f,over);fet+=(req-fet)*(req>fet?at:rel);
   float fg=fet*ramp[22].getNextValue(),g=gain(-fg);maxF=std::max(maxF,fg);
   a*=g;power+=detect*(a*a-power);
   float excess=Decibels::gainToDecibels(std::sqrt(std::max(0.f,power)))+9+.32f*ramp[12].getNextValue();
   float want=(.64f+.29f*ramp[13].getNextValue())*std::max(0.f,excess);
   fast+=(want-fast)*(want>fast?oa:fr);slow+=(want-slow)*(want>slow?sa:sr);
   float gr=.5f*(fast+std::max(fast,slow));
   float m=ramp[23].getNextValue()*ramp[15].getNextValue()*.01f;
   float make=ramp[14].getNextValue();
   maxO=std::max(maxO,gr*m);
   g*=1+m*(gain(-gr)*make-1);
   float delay=ramp[16].getNextValue(),fb=ramp[17].getNextValue()*.01f,send=ramp[18].getNextValue()*.01f*ramp[24].getNextValue(),trim=ramp[19].getNextValue();
   auto size=ch[0].delay.size();auto d=size_t(delay);float frac=delay-d;
   for(int c=0;c<nc;c++){
    auto& s=ch[c];float x=data[c][j]*g;
    auto r=(pos+size-d)%size;
    float echo=s.echoLP.tick(s.echoHP.tick(s.delay[r]*(1-frac)+s.delay[(r+size-1)%size]*frac));
    s.delay[pos]=x+fb*echo;data[c][j]=(x+send*echo)*trim;
    peak=std::max(peak,std::abs(data[c][j]));
   }
   pos=(pos+1)%size;
  }
  meters[0]=maxF;meters[1]=maxO;meters[2]=peak;
 }
};
struct Skin:LookAndFeel_V4{
 Skin(){
  setColour(TextButton::buttonColourId,Colour(0xff232226));setColour(TextButton::buttonOnColourId,Colour(0xffdededa));
  setColour(TextButton::textColourOnId,Colours::black);setColour(ComboBox::backgroundColourId,Colour(0xff36363c));
  setColour(Slider::textBoxOutlineColourId,Colours::transparentBlack);
 }
 void drawRotarySlider(Graphics& g,int x,int y,int w,int h,float f,float a,float z,Slider&)override{
  float cx=x+w*.5f,cy=y+h*.5f,r=std::min(w,h)*.42f,ang=a+(z-a)*f;
  for(int i=0;i<=14;i++){
   float t=a+i*(z-a)/14;g.setColour(t<=ang?Colour(0xff51aa93):Colour(0xff838387));
   g.fillEllipse(cx+r*std::sin(t)-1.2f,cy-r*std::cos(t)-1.2f,2.4f,2.4f);
  }
  r*=.84f;
  g.setColour(Colours::black.withAlpha(.55f));g.fillEllipse(cx-r,cy-r+4,r*2,r*2);
  g.setGradientFill(ColourGradient(Colour(0xffffffff),cx-r*.6f,cy-r,Colour(0xffbfbeb9),cx+r*.5f,cy+r,false));
  g.fillEllipse(cx-r,cy-r,r*2,r*2);g.setColour(Colour(0xff25252a));g.drawEllipse(cx-r,cy-r,r*2,r*2,1);
  g.drawLine(cx+.45f*r*std::sin(ang),cy-.45f*r*std::cos(ang),cx+.93f*r*std::sin(ang),cy-.93f*r*std::cos(ang),3);
 }
};
struct Panel:AudioProcessorEditor,private Timer{
 Rack& rack;Skin skin;
 Slider knobs[20];ComboBox choices[20];TextButton on[5],presets[3];
 std::unique_ptr<State::SliderAttachment> sa[20];std::unique_ptr<State::ComboBoxAttachment> ca[20];std::unique_ptr<State::ButtonAttachment> ba[5];
 float levels[3]{};
 void lamps(){
  for(int i=0;i<5;i++)on[i].setButtonText(on[i].getToggleState()?"ACTIVE":"BYPASS");
 }
 Panel(Rack& p):AudioProcessorEditor(p),rack(p){
  setLookAndFeel(&skin);
  for(int i=0;i<20;i++){
   int x=22+i/4*192,y=250+i%4*100;auto c=controls[i];
   if(options(i).size()){
    auto& b=choices[i];addAndMakeVisible(b);b.addItemList(options(i),1);b.setBounds(x+17,y+28,142,30);b.setName(c.label);
    ca[i]=std::make_unique<State::ComboBoxAttachment>(p.tree,c.id,b);
   }else{
    auto& s=knobs[i];addAndMakeVisible(s);s.setName(c.label);s.setColour(Slider::textBoxTextColourId,i/4%2?Colours::white:Colour(0xff202022));s.setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle(Slider::TextBoxBelow,false,106,18);s.setBounds(x+26,y+5,124,80);
    sa[i]=std::make_unique<State::SliderAttachment>(p.tree,c.id,s);
    s.setTextValueSuffix(c.unit);s.setDoubleClickReturnValue(true,sounds[0][i]);
   }
  }
  for(int i=0;i<5;i++){
   auto& b=on[i];addAndMakeVisible(b);b.setBounds(70+i*192,151,80,25);b.setClickingTogglesState(true);
   b.setTooltip(i==4?"Echo only. Output stays active.":"Toggle processing");b.setName(String(names[i])+" enabled");b.setButtonText(i==4?"ECHO":"IN");
   ba[i]=std::make_unique<State::ButtonAttachment>(p.tree,switches[i],b);
  }
  for(int i=0;i<3;i++){
   auto& b=presets[i];addAndMakeVisible(b);b.setButtonText(programs[i]);b.setBounds(538+i*145,23,138,32);
   b.onClick=[this,i]{rack.preset(i);};
  }
  lamps();setSize(988,720);startTimerHz(30);
 }
 ~Panel()override{stopTimer();setLookAndFeel(nullptr);}
 void timerCallback()override{
  for(int i=0;i<3;i++){float a=rack.meters[i].load();levels[i]=std::max(a,levels[i]*.90f);}
  lamps();repaint(0,177,988,56);
 }
 void paint(Graphics& g)override{
  Colour paper(0xfff2f1ee),ink(0xff24242b);
  g.fillAll(Colour(0xffe6e5e1));
  auto text=[&](String t,int x,int y,int w,int h,float size,Colour colour){
   g.setColour(colour);g.setFont(FontOptions(size,Font::bold));g.drawText(t,x,y,w,h,Justification::centred);};
  text("TONAL BOY AUDIO",15,24,155,30,16,ink);text("Night Rack",165,16,178,42,32,ink);
  text("LOAD SCENE",424,23,110,32,13,ink);
  const char* sub[]={"MIC COLOUR","CLASS A","FET COMPRESSOR","OPTICAL LEVELLER","ECHO + OUTPUT"};
  for(int i=0;i<5;i++){
   int x=22+192*i;Colour c=i%2?Colour(0xff292931):paper, fg=i%2?paper:ink;
   for(int j=10;j>0;j--){g.setColour(Colours::black.withAlpha(.022f));g.fillRoundedRectangle(x-j*.45f,82+j,176+j*.9f,606,11);}
   g.setGradientFill(ColourGradient(c.brighter(.06f),x,80,c.darker(.055f),x+176,680,false));g.fillRoundedRectangle(x,78,176,606,11);
   if(i==0){
    Random random(723);
    for(int j=0;j<170;j++){
     float cx=x+30+random.nextFloat()*98,cy=626+random.nextFloat()*46,r=2+random.nextFloat()*13;
     Colour dye=cy>649?Colour(0xfffc7740):Colour(0xff23b9b7);
     g.setGradientFill(ColourGradient(dye.withAlpha(.15f),cx,cy,dye.withAlpha(0.f),cx+r,cy,true));
     g.fillEllipse(cx-r,cy-r,2*r,2*r);
    }
   }
   g.setColour(ink);g.drawRoundedRectangle(x,78,176,606,11,2.4f);
   for(int dx:{12,164})for(int y:{91,671}){g.setColour(fg);g.drawEllipse(x+dx-3,y-3,6,6,1);g.drawLine(x+dx-2,y-2,x+dx+2,y+2);}
   text(String(names[i]).toUpperCase(),x,97,176,28,22,fg);text(sub[i],x,124,176,16,12,fg);
   bool lit=on[i].getToggleState();
   if(lit){g.setGradientFill(ColourGradient(Colour(0x8851ee40),x+88,187,Colour(0x0051ee40),x+98,187,true));g.fillEllipse(x+78,177,20,20);}
   g.setColour(lit?Colour(0xff34bd25):Colours::grey);g.fillEllipse(x+85,184,6,6);
   if(i>=2){
    float db=i==4?Decibels::gainToDecibels(levels[2],-70.f):levels[i-2];
    float f=jlimit(0.f,1.f,i==4?(db+48)/48:db/18);
    text(String(i==4?"OUT  ":"GR  ")+String(db,1)+(i==4?" dBFS":" dB"),x,196,176,17,12,fg);
    for(int k=0;k<24;k++){g.setColour(k<f*24?(k>20?Colours::orangered:Colour(0xff26b281)):fg.withAlpha(.35f));g.fillRect(x+29+5*k,216,3,5);}
   }else text(i==0?"01   /   SOURCE":"02   /   PREAMP",x,199,176,20,12,fg.withAlpha(.7f));
   for(int k=0;k<4;k++)text(String(controls[i*4+k].label).toUpperCase(),x,236+100*k,176,20,14,fg);
  }
  text("TONAL BOY AUDIO     /     VOCAL SERIES                                      NIGHT RACK     0.1",0,690,988,26,12,ink);
 }
};
AudioProcessorEditor* Rack::createEditor(){return new Panel(*this);}
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(){return new night::Rack();}
