import json
def O(*p): return [{"value":v,"label":l} for v,l in p]
def F(key,label,kind,**k):
    d={"key":key,"label":label,"kind":kind}; d.update(k); return d
def S(t,*f): return {"title":t,"fields":list(f)}
common=[
 S("Clock",
   F("cst","Clock face","choice",options=O((0,"Digital"),(1,"Analog, with the date, weather and followers in the middle"))),
   F("h24","24-hour clock","toggle"),
   F("apm","Show AM or PM beside the minutes (12-hour digital clock)","toggle"),
   F("asc","Seconds hand (analog clock)","toggle"),
   F("rot","Seconds each item shows when several rotate (0 = no rotation)","number",min=0,max=60)),
 S("Colors",
   F("ctm","Time","color"),F("cdt","Date","color"),F("ctp","Temperature","color"),
   F("chi","High temperature","color"),F("clo","Low temperature","color"),F("cfl","Follower count","color")),
 S("Brightness",
   F("br","Brightness (5-255)","number",min=5,max=255),
   F("nbr","Night brightness (0-255)","number",min=0,max=255),
   F("ns","Night starts (hour, 0-23)","number",min=0,max=23),
   F("ne","Night ends (hour, 0-23)","number",min=0,max=23)),
 S("Place and weather",
   F("place","ZIP code or city","text"),
   F("lat","Latitude","decimal",min=-90,max=90,step=0.001),
   F("lon","Longitude","decimal",min=-180,max=180,step=0.001),
   F("tzi","Time zone","choice",options=O((0,"Eastern"),(1,"Central"),(2,"Mountain"),(3,"Arizona"),(4,"Pacific"),(5,"Alaska"),(6,"Hawaii"))),
   F("met","Metric (degrees C)","toggle")),
 S("TikTok followers",
   F("relay","Relay address (https://...)","text"),
   F("tkey","Connect code","secret",writeOnly=True),
   F("fmin","Minutes between follower screens (0 = only when it goes up)","number",min=0,max=120),
   F("asec","Seconds the follower screen stays up","number",min=3,max=60)),
 S("Bitcoin miner",
   F("mon","Mine Bitcoin (a lottery ticket, not income; makes the chip warmer)","toggle"),
   F("mhost","Pool address","text"),
   F("mport","Pool port","number",min=1,max=65535),
   F("maddr","Your Bitcoin address (add .name for a worker name)","text"),
   F("mdiff","Share difficulty to ask for","decimal",min=0.00001,max=1000000,step=0.001,advanced=True),
   F("mduty","Mining duty, percent of the time","number",min=10,max=100),
   F("mcore","Processor core","choice",options=O((0,"Core 0 (shares with Wi-Fi)"),(1,"Core 1 (shares with the sign's loop)")),advanced=True),
   F("mfps","Screen redraws per second while mining","number",min=1,max=5,advanced=True),
   F("mdep","Panel color depth","choice",options=O((3,"3 bits, lightest"),(4,"4 bits, normal"),(5,"5 bits, smoother")),advanced=True),
   F("mmin","Show the miner screen every N minutes (0 = never)","number",min=0,max=240),
   F("msec","Seconds the miner screen stays up","number",min=3,max=60)),
 S("Wi-Fi",
   F("ssid","Wi-Fi network","text",localOnly=True),
   F("wpass","Wi-Fi password","secret",writeOnly=True,localOnly=True)),
]
dboard=[S("Adapter board",F("shd","SeenGreat adapter version","choice",options=O((1,"V1.x"),(2,"V2.x")),advanced=True))]
days=O((1,"Sun"),(2,"Mon"),(4,"Tue"),(8,"Wed"),(16,"Thu"),(32,"Fri"),(64,"Sat"))
s3=[
 S("Sound and microphones",
   F("avol","Volume (0 = silent)","number",min=0,max=100),
   F("afol","Chime when a new follower arrives","toggle"),
   F("ahr","Chime on the hour","toggle"),
   F("aq","Stay quiet during the night hours","toggle"),
   F("mmd","Microphones are used for","choice",options=O((0,"Nothing"),(1,"Sound screen and double clap"),(2,"Voice commands (say Computer first)"))),
   F("mgn","Microphone gain (0-14)","number",min=0,max=14,advanced=True),
   F("clp","Double clap shows","choice",options=O((0,"Nothing"),(1,"The follower screen"),(2,"The sound screen"),(3,"The mining screen"))),
   F("csn","Clap sensitivity (1-10)","number",min=1,max=10),
   F("lds","Show the sound screen when the room gets loud","toggle"),
   F("ldl","How loud counts as loud (1 = very loud, 10 = quiet)","number",min=1,max=10),
   F("sds","Seconds the sound screen stays up","number",min=3,max=120),
   F("asw","Swap the speaker and microphone data pins","toggle",advanced=True)),
 S("Alarm settings",
   F("snz","Snooze minutes","number",min=1,max=60),
   F("aav","Alarm volume","number",min=5,max=100),
   F("arp","Seconds to rise from quiet to full volume (0 = no rise)","number",min=0,max=300),
   F("amx","Stop ringing by itself after (minutes)","number",min=1,max=60)),
]
for i in range(4):
    s3.append(S("Alarm %d"%(i+1),
      F("a%de"%i,"On","toggle"),
      F("a%dt"%i,"Time","time"),
      F("a%dd"%i,"Days","bitmask",options=days),
      F("a%df"%i,"Sound clip from the SD card (blank = a random clip)","text",picker="clips")))
def sec(l): return ",".join(json.dumps(x,separators=(',',':')) for x in l)
open('/home/claude/audio/schema_common.json','w').write(sec(common))
open('/home/claude/audio/schema_d.json','w').write(","+sec(dboard))
open('/home/claude/audio/schema_s3.json','w').write(","+sec(s3))
print(len(sec(common)),len(sec(s3)))
# key list
keys=[f["key"] for l in (common,dboard,s3) for s in l for f in s["fields"]]
open('/home/claude/audio/schema_keys.txt','w').write("\n".join(keys)); print(len(keys))
