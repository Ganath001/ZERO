const {chromium}=require('playwright');const http=require('http'),fs=require('fs'),path=require('path');
const srv=http.createServer((q,s)=>{const f=path.join(__dirname,decodeURIComponent(q.url.split('?')[0].split('#')[0]));fs.readFile(f,(e,d)=>{if(e){s.writeHead(404);return s.end();}
 s.writeHead(200,{'Content-Type':f.endsWith('.js')?'text/javascript':f.endsWith('.json')?'application/json':f.endsWith('.html')?'text/html':'image/'+path.extname(f).slice(1)});s.end(d);});}).listen(8765);
(async()=>{const b=await chromium.launch({args:['--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
 for(const v of process.argv.slice(2)){const p=await b.newPage({viewport:{width:1600,height:900}});p.on('console',m=>console.log(v,m.text()));p.on('pageerror',e=>console.log(v,'ERR',e.message));
  await p.goto('http://localhost:8765/index.html?sh='+(process.env.SH||0)+'#'+v);await p.waitForFunction('window.DONE',null,{timeout:300000});
  await p.screenshot({path:`shot_${v}.png`});console.log('shot',v);await p.close();}
 await b.close();srv.close();})();
