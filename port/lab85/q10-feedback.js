'use strict';
'require baseclass';
'require ui';

// No router-side preference or tracking. The origin already scopes this key.
const key = 'q10-feedback-Lab85';
function seen() {
 try { if (localStorage.getItem(key) === '1') return true; } catch (_) {}
 try { if (sessionStorage.getItem(key) === '1') return true; } catch (_) {}
 try { return document.cookie.split(';').some(v => v.trim() === key + '=1'); }
 catch (_) { return false; }
}
function remember() {
 try { localStorage.setItem(key, '1'); return; } catch (_) {}
 try { sessionStorage.setItem(key, '1'); return; } catch (_) {}
 try { document.cookie = key + '=1; Path=/; SameSite=Strict'; } catch (_) {}
}
function show() {
 if (!L.env.sessionid || /^0+$/.test(L.env.sessionid) || seen()) return;
 // Never replace a password, apply or upgrade dialog.
 if (document.body.classList.contains('modal-overlay-active')) {
  const watch = new MutationObserver(() => {
   if (!document.body.classList.contains('modal-overlay-active')) {
    watch.disconnect();
    show();
   }
  });
  watch.observe(document.body, { attributes: true, attributeFilter: ['class'] });
  return;
 }
 function dismiss() { remember(); ui.hideModal(); }
 ui.showModal('测试版提示', [
  E('p', {style:'line-height:1.8'}, [
   '您正在使用测试版本，反馈问题时，请将 ',
   E('a', {href:L.url('admin/status/logs/syslog'), click:dismiss}, ['状态 → 系统日志']),
   ' 内的系统日志、内核日志一并发给开发者。'
  ]),
  E('p', {style:'line-height:1.8'}, ['只会抱怨问题将永远不会得到修复。']),
  E('div', {class:'right'}, [
   E('button', {type:'button', class:'btn cbi-button cbi-button-apply', click:dismiss}, ['我知道了'])
  ])
 ]);
}
if (L.loaded) show();
else document.addEventListener('luci-loaded', show, {once:true});
return baseclass.extend({});
