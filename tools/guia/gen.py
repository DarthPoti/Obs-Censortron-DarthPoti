#!/usr/bin/env python3
# Censortron by DarthPoti - imagenes de la guia (HTML -> PNG con render.js)
import os, html
OUT = os.path.dirname(os.path.abspath(__file__))
BG, PANEL, PANEL2, RED, BLUE, LIGHT, GREY = '#11161d', '#1a212b', '#232c38', '#cf4655', '#3e8fd6', '#e6ebf0', '#7d8896'

T = {
 'es': dict(
  tag='Tapa las palabrotas antes de que salgan al directo',
  b1='100 % local', b2='Sin internet', b3='Gratis', b4='Win · Mac · Linux',
  news='NOVEDADES', n1='10 veces menos pitidos sin motivo', n2='41 palabras normales en la lista segura', n3='Las palabrotas, igual de tapadas',
  mixer='Mezclador de audio', mic='Mic/Aux', desk='Audio del escritorio', filt='Filtros', props='Propiedades', hide='Ocultar',
  afilt='Filtros de audio', add='Añadir filtro', f1='Compresor', f2='Supresión de ruido', f3='Puerta de ruido',
  delay='Retardo', fast='Detector rápido', sens='Sensibilidad', media='Media (recomendada)', snd='Sonido de censura', beep='Pitido clásico', listen='Escuchar sonido',
  mic2='Micrófono', cam='Cámara', game='Juego', live='DIRECTO', insync='Imagen y sonido a la par',
  vfilt='Censortron: retardo de vídeo',
  wl='palabras.txt', white='Lista blanca', reload='Recargar listas', autosave='Se recarga sola al guardar',
  hk='Atajos de teclado', hk1='Censortron: activar censura', hk2='Censortron: pausar censura', upd='Hay una nueva versión de Censortron',
  done='¡LISTO!', test='Haz una prueba', rec='GRABAR',
 ),
 'en': dict(
  tag='Covers swear words before they reach your stream',
  b1='100% local', b2='Offline', b3='Free', b4='Win · Mac · Linux',
  news="WHAT'S NEW", n1='10x fewer false beeps', n2='41 normal words now on the safe list', n3='Swear words still covered',
  mixer='Audio Mixer', mic='Mic/Aux', desk='Desktop Audio', filt='Filters', props='Properties', hide='Hide',
  afilt='Audio filters', add='Add filter', f1='Compressor', f2='Noise Suppression', f3='Noise Gate',
  delay='Delay', fast='Fast detector', sens='Sensitivity', media='Medium (recommended)', snd='Censor sound', beep='Classic beep', listen='Listen to sound',
  mic2='Microphone', cam='Camera', game='Game', live='LIVE', insync='Picture and sound in sync',
  vfilt='Censortron: video delay',
  wl='palabras.txt', white='Safe list', reload='Reload lists', autosave='Reloads when you save',
  hk='Hotkeys', hk1='Censortron: enable censoring', hk2='Censortron: pause censoring', upd='A new version of Censortron is available',
  done='ALL SET!', test='Do a test', rec='REC',
 ),
}

CSS = f'''
@font-face{{font-family:Osw;src:url(TK3_WkUHHAIjg75cFRf3bXL8LICs1xZogUE.ttf)}}
@font-face{{font-family:Mono;src:url(J7aHnp1uDWRBEqV98dVQztYldFc7pA.ttf)}}
*{{box-sizing:border-box;margin:0;padding:0}}
body{{width:560px;height:260px;overflow:hidden;background:{BG};font-family:'DejaVu Sans',sans-serif;color:{LIGHT}}}
#stage{{position:relative;width:560px;height:260px;overflow:hidden;
 background:radial-gradient(ellipse at 80% 0%,#1d2a3a 0%,transparent 60%),radial-gradient(ellipse at 0% 100%,#2a1a20 0%,transparent 55%),{BG}}}
.grid{{position:absolute;inset:0;background-image:linear-gradient(#ffffff08 1px,transparent 1px),linear-gradient(90deg,#ffffff08 1px,transparent 1px);background-size:20px 20px}}
.osw{{font-family:Osw;letter-spacing:.5px}}
.mono{{font-family:Mono}}
.win{{position:absolute;background:{PANEL};border:1px solid #2e3947;border-radius:6px;box-shadow:0 10px 30px #0008}}
.wt{{height:22px;background:{PANEL2};border-radius:6px 6px 0 0;font-size:10px;color:#aab4c0;padding:5px 9px;border-bottom:1px solid #2e3947}}
.hl{{outline:2px solid {RED};outline-offset:2px;border-radius:4px;box-shadow:0 0 14px {RED}99}}
.btn{{display:inline-block;background:#2b3542;border:1px solid #3a4655;border-radius:4px;padding:4px 10px;font-size:10px;color:{LIGHT}}}
.arrow{{position:absolute;color:{RED};font-size:26px;font-weight:bold}}
.num{{position:absolute;width:20px;height:20px;border-radius:50%;background:{RED};color:#fff;font:bold 11px/20px 'DejaVu Sans';text-align:center;box-shadow:0 2px 8px #0008}}
.meter{{height:6px;border-radius:3px;background:linear-gradient(90deg,#3fae5b 0 55%,#d8b33a 55% 75%,#c9473f 75%);}}
'''

def page(body):
    return f'<!DOCTYPE html><html><head><meta charset="utf-8"><style>{CSS}</style></head><body><div id="stage"><div class="grid"></div>{body}</div></body></html>'

def e(s): return html.escape(s)

def p1(t):
    badges=''.join(f'<span style="border:1px solid #3a4655;background:#1a212bcc;border-radius:12px;padding:4px 10px;font-size:11px;margin:0 4px;">{e(b)}</span>' for b in (t['b1'],t['b2'],t['b3'],t['b4']))
    return page(f'''
<img src="censortron-horizontal-fondo-oscuro.svg" style="position:absolute;left:50%;top:34px;transform:translateX(-50%);height:118px">
<div style="position:absolute;top:168px;width:100%;text-align:center;font-size:15px;color:{LIGHT}">{e(t['tag'])}</div>
<div style="position:absolute;top:204px;width:100%;text-align:center">{badges}</div>''')

def news(t, ver):
    items=''.join(f'<div style="margin:9px 0;font-size:15px"><span style="color:{RED};font-weight:bold">✚</span>&nbsp; {e(x)}</div>' for x in (t['n1'],t['n2'],t['n3']))
    return page(f'''
<img src="censortron-icono.svg" style="position:absolute;left:40px;top:56px;height:148px">
<div style="position:absolute;left:214px;top:40px">
 <div class="osw" style="color:{RED};font-size:15px;letter-spacing:3px">{e(t['news'])}</div>
 <div class="osw" style="font-size:52px;line-height:60px;font-weight:bold">v{ver}</div>
 {items}
</div>''')

def p2(t):
    return page(f'''
<div class="win" style="left:22px;top:30px;width:250px;height:200px">
 <div class="wt">{e(t['mixer'])}</div>
 <div style="padding:12px 12px 0">
  <div style="display:flex;justify-content:space-between;font-size:11px"><b>{e(t['mic'])}</b><span class="hl" style="padding:0 4px">⚙</span></div>
  <div class="meter" style="margin:8px 0 14px"></div>
  <div style="display:flex;justify-content:space-between;font-size:11px;color:#aab4c0"><span>{e(t['desk'])}</span><span>⚙</span></div>
  <div class="meter" style="margin:8px 0;width:60%"></div>
 </div>
 <div class="win" style="left:150px;top:58px;width:118px;font-size:11px;padding:4px 0">
  <div style="padding:4px 10px;color:#aab4c0">{e(t['hide'])}</div>
  <div style="padding:4px 10px;background:{BLUE};color:#fff">{e(t['filt'])}</div>
  <div style="padding:4px 10px;color:#aab4c0">{e(t['props'])}</div>
 </div>
</div>
<div class="num" style="left:160px;top:44px">1</div>
<div class="arrow" style="left:282px;top:104px">➜</div>
<div class="win" style="left:318px;top:30px;width:222px;height:200px">
 <div class="wt">{e(t['afilt'])} — {e(t['mic'])}</div>
 <div style="position:absolute;left:10px;bottom:10px"><span class="btn hl" style="font-size:13px;padding:1px 9px">+</span></div>
 <div class="win" style="left:28px;top:70px;width:184px;font-size:10.5px;padding:4px 0">
  <div style="padding:4px 10px;color:#aab4c0">{e(t['f1'])}</div>
  <div style="padding:5px 10px;background:{BLUE};color:#fff;font-weight:bold">Censortron by DarthPoti</div>
  <div style="padding:4px 10px;color:#aab4c0">{e(t['f2'])}</div>
  <div style="padding:4px 10px;color:#aab4c0">{e(t['f3'])}</div>
 </div>
</div>
<div class="num" style="left:362px;top:203px">2</div>
<div class="num" style="left:500px;top:100px">3</div>''')

def p3(t):
    row=lambda label,ctl,hl='': f'<div style="display:flex;align-items:center;margin:9px 0;font-size:11.5px"><div style="width:140px;text-align:right;color:#aab4c0;padding-right:12px">{e(label)}</div><div class="{hl}">{ctl}</div></div>'
    slider=f'<div style="display:flex;align-items:center;gap:8px"><div style="width:150px;height:4px;background:#3a4655;border-radius:2px;position:relative"><div style="width:22%;height:4px;background:{BLUE};border-radius:2px"></div><div style="position:absolute;left:20%;top:-5px;width:14px;height:14px;border-radius:50%;background:{LIGHT}"></div></div><span class="btn">1500 ms</span></div>'
    check=f'<span style="display:inline-block;width:14px;height:14px;background:{BLUE};border-radius:3px;color:#fff;font-size:11px;line-height:14px;text-align:center">✓</span>'
    combo=lambda v: f'<span class="btn" style="min-width:170px;display:inline-flex;justify-content:space-between">{e(v)}<span>▾</span></span>'
    return page(f'''
<div class="win" style="left:40px;top:16px;width:480px;height:228px">
 <div class="wt">Censortron by DarthPoti</div>
 <div style="padding:8px 14px">
  {row(t['delay'],slider,'hl')}
  {row(t['fast'],check+' ', 'hl')}
  {row(t['sens'],combo(t['media']))}
  {row(t['snd'],combo(t['beep']))}
  {row('',f'<span class="btn hl" style="padding:5px 12px">🔊 {e(t["listen"])}</span>')}
 </div>
</div>''')

def p4(t):
    def track(y,label,icon,color):
        return f'''<div style="position:absolute;left:24px;top:{y}px;width:90px;font-size:12px;text-align:right">{icon} {e(label)}</div>
<div style="position:absolute;left:126px;top:{y-2}px;width:250px;height:22px;background:#1a212b;border:1px solid #2e3947;border-radius:4px"></div>
<div style="position:absolute;left:126px;top:{y-2}px;width:120px;height:22px;background:repeating-linear-gradient(45deg,{color}55 0 6px,{color}33 6px 12px);border:1px solid {color};border-radius:4px;font:bold 11px/20px Mono;text-align:center;color:{LIGHT}">+1500 ms</div>'''
    return page(f'''
<div style="position:absolute;left:24px;top:18px;font-size:12px;color:#aab4c0">{e(t['vfilt'])}</div>
{track(60,t['mic2'],'🎙',RED)}
{track(110,t['cam'],'📷',BLUE)}
{track(160,t['game'],'🎮',BLUE)}
<div style="position:absolute;left:246px;top:44px;width:2px;height:150px;background:{LIGHT}"></div>
<div class="arrow" style="left:388px;top:96px">➜</div>
<div style="position:absolute;left:426px;top:92px;width:110px;height:44px;border:2px solid {RED};border-radius:6px;text-align:center" class="osw"><div style="font-size:20px;line-height:40px;color:{LIGHT}"><span style="color:{RED}">●</span> {e(t['live'])}</div></div>
<div style="position:absolute;left:24px;top:214px;width:520px;text-align:center;font-size:13px">✅ {e(t['insync'])}</div>''')

def p5(t):
    words=['c*****','g*******','j****','m*****','p****','w***']
    lines=''.join(f'<div><span style="color:#56606e;display:inline-block;width:22px">{i+1}</span>{w}</div>' for i,w in enumerate(words))
    return page(f'''
<div class="win" style="left:30px;top:22px;width:250px;height:214px">
 <div class="wt">📄 {e(t['wl'])}</div>
 <div class="mono" style="padding:10px 12px;font-size:14px;line-height:23px">{lines}</div>
</div>
<div class="win" style="left:300px;top:22px;width:230px;height:120px">
 <div class="wt">📄 {e(t['white'])}</div>
 <div class="mono" style="padding:10px 12px;font-size:14px;line-height:23px;color:#8fd19e"><div>✓ disputa</div><div>✓ computadora</div></div>
</div>
<div style="position:absolute;left:300px;top:160px"><span class="btn hl" style="padding:6px 14px;font-size:12px">⟳ {e(t['reload'])}</span></div>
<div style="position:absolute;left:300px;top:204px;font-size:11.5px;color:#aab4c0">💾 {e(t['autosave'])}</div>''')

def p6(t):
    key=lambda k: f'<span class="mono" style="background:#2b3542;border:1px solid #4a5563;border-bottom-width:3px;border-radius:4px;padding:2px 7px;font-size:12px">{k}</span>'
    return page(f'''
<div class="win" style="left:30px;top:20px;width:500px;height:130px">
 <div class="wt">⌨ {e(t['hk'])}</div>
 <div style="padding:14px 16px;font-size:12px">
  <div class="hl" style="display:flex;justify-content:space-between;align-items:center;padding:6px 8px;margin-bottom:12px"><span>{e(t['hk1'])}</span><span>{key('Ctrl')} + {key('F9')}</span></div>
  <div style="display:flex;justify-content:space-between;align-items:center;padding:6px 8px"><span>{e(t['hk2'])}</span><span>{key('Ctrl')} + {key('F10')}</span></div>
 </div>
</div>
<div class="win" style="left:110px;top:172px;width:340px;height:56px;display:flex;align-items:center;gap:12px;padding:0 16px">
 <span style="font-size:24px">🔔</span><span style="font-size:12.5px">{e(t['upd'])}</span>
</div>''')

def p7(t):
    return page(f'''
<div style="position:absolute;left:62px;top:50px;width:150px;height:150px;border-radius:50%;border:6px solid {RED};display:flex;align-items:center;justify-content:center;box-shadow:0 0 30px {RED}66"><span style="font-size:84px;color:{LIGHT};line-height:1">✓</span></div>
<div style="position:absolute;left:250px;top:58px">
 <div class="osw" style="font-size:46px;font-weight:bold;line-height:54px">{e(t['done'])}</div>
 <div style="margin-top:14px;font-size:14px;display:flex;align-items:center;gap:10px">{e(t['test'])} <span class="btn" style="color:#fff;background:#8a2a33;border-color:{RED}">● {e(t['rec'])}</span></div>
 <div class="mono" style="margin-top:22px;font-size:13px;color:#9fb3c8">github.com/DarthPoti/<br>Obs-Censortron-DarthPoti</div>
</div>''')

if __name__ == '__main__':
    import sys
    ver = sys.argv[1] if len(sys.argv) > 1 else '1.3.0'
    for lang, t in T.items():
        for name, fn in [('paso-1', p1), ('paso-2', p2), ('paso-3', p3), ('paso-4', p4), ('paso-5', p5), ('paso-6', p6), ('paso-7', p7)]:
            open(os.path.join(OUT, f'{lang}-{name}.html'), 'w').write(fn(t))
        open(os.path.join(OUT, f'{lang}-novedades.html'), 'w').write(news(t, ver))
    print('ok')
