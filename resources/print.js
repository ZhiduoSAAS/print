/*!
 * 智朵软联打印客户端 · 浏览器桥接脚本
 *
 * 集成方式：
 *   <script src="https://local.saimole.cn:8483/print.js"></script>
 *   测试与正式环境统一使用 local.saimole.cn
 *
 * 加载后暴露全局对象 window.ZhiDuoPrint（同时提供别名 window.ZD）。
 * 内部通过 fetch 调用本地 HTTPS 接口。
 */
(function () {
  'use strict';

  // 脚本由本地客户端提供；用脚本自身的 src 取 origin，页面与客户端不同源也正确。
  function detectBase() {
    try {
      var el = document.currentScript;
      if (!el) {
        var scripts = document.getElementsByTagName('script');
        for (var i = scripts.length - 1; i >= 0; i--) {
          if (/\/print\.js(\?|$)/.test(scripts[i].src || '')) {
            el = scripts[i];
            break;
          }
        }
      }
      if (el && el.src) {
        var url = new URL(el.src);
        return url.origin;
      }
    } catch (e) {
      // 忽略并走回退
    }
    // 回退：同源页面注入时可用
    return (window.location && window.location.origin) || '';
  }

  var BASE = detectBase();

  function request(method, path, body) {
    var opt = { method: method, headers: {} };
    if (body !== undefined && body !== null) {
      opt.headers['Content-Type'] = 'application/json';
      opt.body = JSON.stringify(body);
    }
    return fetch(BASE + path, opt).then(function (r) {
      return r
        .json()
        .catch(function () {
          return {};
        });
    });
  }

  var api = {
    version: '1.0.0',
    baseUrl: BASE,

    // 检测客户端是否在运行
    status: function () {
      return request('GET', '/status');
    },

    // 获取本机打印机列表：[{name, is_default, status}]
    getPrinters: function () {
      return request('GET', '/printers');
    },

    // 打印（通用入口）。cfg 结构见 docs/本地集成接口.md
    // { printer, copies, config:{...}, lines:[{text, align}] }
    print: function (cfg) {
      return request('POST', '/print', cfg);
    },

    // 打印贺卡（print 的别名，语义更明确）
    printCard: function (cfg) {
      return request('POST', '/print', cfg);
    },

    // 打印 HTML 贺卡：cfg = { printer, copies, config:{size,card_style,padding}, html }
    printHtml: function (cfg) {
      return request('POST', '/print', cfg);
    }
  };

  window.ZhiDuoPrint = api;
  window.ZD = api;
})();
