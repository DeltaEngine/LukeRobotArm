#pragma once

// http://<address>/picture: shows the stream of port 81 and opens it again by itself after a gap
static const char picturePage[] = R"HTML(<!doctype html><html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>Luke picture</title><style>
body{font:1rem/1.5 system-ui,sans-serif;margin:0;background:#1a1a1a;color:#eee;text-align:center}
img{max-width:100%;max-height:92vh}p{margin:.25rem}</style></head><body><img id="picture" alt=""><p id="text" role="status">Opening the picture...</p><script>
const text=document.getElementById('text'),picture=document.getElementById('picture');
const find=(data,start)=>{for(let i=start;i+3<data.length;i++)if(data[i]===13&&data[i+1]===10&&data[i+2]===13&&data[i+3]===10)return i;return -1};
const show=jpeg=>{const old=picture.src;picture.src=URL.createObjectURL(new Blob([jpeg],{type:'image/jpeg'}));if(old)URL.revokeObjectURL(old);text.textContent=''};
const watch=async()=>{const stop=new AbortController();let timer;
const alive=()=>{clearTimeout(timer);timer=setTimeout(()=>stop.abort(),5000)};
try{alive();const answer=await fetch('http://'+location.hostname+':81/',{signal:stop.signal,cache:'no-store'});
if(!answer.ok)return await answer.text();const reader=answer.body.getReader();let data=new Uint8Array(0);
for(;;){const {done,value}=await reader.read();if(done)break;alive();
const all=new Uint8Array(data.length+value.length);all.set(data);all.set(value,data.length);data=all;
for(;;){const end=find(data,2);if(end<0)break;const size=/Content-Length: (\d+)/.exec(new TextDecoder().decode(data.subarray(0,end)));
if(!size){data=data.slice(end+4);continue}const last=end+4+Number(size[1]);if(data.length<last)break;show(data.slice(end+4,last));data=data.slice(last)}}
}catch{}finally{clearTimeout(timer);stop.abort()}return 'The picture stopped'};
(async()=>{for(;;){text.textContent=await watch()+', trying again...';await new Promise(done=>setTimeout(done,1000))}})();
</script></body></html>)HTML";
