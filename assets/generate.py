"""Generate original neutral keycap and pointer artwork. No third-party assets."""
from pathlib import Path
from html import escape
root=Path(__file__).parent
for name,label in {"w":"W","a":"A","s":"S","d":"D","shift":"↑","ctrl":"Ctrl","space":"Space","e":"E","r":"R","f":"F","m":"M","esc":"Esc","tab":"Tab","lmb":"LMB","rmb":"RMB","mmb":"MMB"}.items():
    length=max(40,len(label)*9+14)
    content=f'<svg xmlns="http://www.w3.org/2000/svg" width="{length}" height="32" viewBox="0 0 {length} 32"><rect x="1" y="1" width="{length-2}" height="30" rx="6" fill="#eef2f4" stroke="#5d707b" stroke-width="2"/><text x="{length/2}" y="17" text-anchor="middle" dominant-baseline="middle" font-family="sans-serif" font-weight="700" font-size="12" fill="#17212a">{escape(label)}</text></svg>'
    (root/f"{name}.svg").write_text(content+"\n",encoding="utf-8")
(root/"pointer.svg").write_text('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 18 24"><path d="M1 1L16 14H9L12 21L8 23L5 16L1 21Z" fill="#ecf7f6" stroke="#1b3035" stroke-width="1.5"/></svg>\n',encoding="utf-8")
