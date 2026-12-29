/* SmartPet GPS map (WebView2 + Leaflet + OpenStreetMap).
 * Data is pushed by Qt through PostWebMessageAsJson only after mapReady.
 * Marker/Polyline updates never reload the page or recreate the map.
 */
(function () {
  'use strict';

  var DEFAULT_CENTER = [35.0, 105.0];
  var DEFAULT_ZOOM = 4;

  var statusEl = document.getElementById('map-status');
  var map = null;
  var polyline = null;
  var currentMarker = null;
  var historyMarker = null;
  var hasFitted = false;
  var state = {
    device_id: '',
    online: false,
    fix_status: 'unavailable',
    fix_status_text: '',
    valid: false,
    has_last_valid: false,
    last_error: ''
  };

  function postToQt(message) {
    try {
      if (window.chrome && window.chrome.webview) {
        window.chrome.webview.postMessage(message);
        return true;
      }
    } catch (err) {
      console.error('postToQt failed', err);
    }
    return false;
  }

  function coordValid(lat, lon) {
    return typeof lat === 'number' && typeof lon === 'number' &&
      isFinite(lat) && isFinite(lon) &&
      lat >= -90 && lat <= 90 && lon >= -180 && lon <= 180;
  }

  function statusText(data) {
    if (!data.online) return '设备离线';
    if (data.fix_status === 'fixed') return '已定位';
    if (data.fix_status === 'searching') return '搜索卫星';
    if (data.fix_status === 'no_fix') return '暂无有效定位';
    if (data.fix_status === 'unavailable') return '定位不可用';
    return data.fix_status_text || '等待定位状态';
  }

  function setStatusClass(data) {
    if (!statusEl) return;
    var cls = 'map-pill';
    if (!data.online) {
      cls += ' offline';
    } else if (data.fix_status === 'fixed' && data.valid) {
      cls += ' online-fixed';
    } else if (data.fix_status === 'searching' || data.fix_status === 'no_fix') {
      cls += ' online-searching online-no_fix';
    }
    statusEl.className = cls;
  }

  function updateStatus(data) {
    if (!statusEl) return;
    statusEl.textContent = statusText(data);
    setStatusClass(data);
    statusEl.title = data.last_error || '';
  }

  function initMap() {
    L.Icon.Default.imagePath = 'leaflet/images/';
    map = L.map('map', {
      zoomControl: true,
      attributionControl: true,
      preferCanvas: true
    }).setView(DEFAULT_CENTER, DEFAULT_ZOOM);

    L.tileLayer('https://tile.openstreetmap.org/{z}/{x}/{y}.png', {
      maxZoom: 19,
      attribution: '&copy; <a href="https://www.openstreetmap.org/copyright" target="_blank" rel="noopener">OpenStreetMap</a> contributors'
    }).addTo(map);

    polyline = L.polyline([], {
      color: '#2563eb',
      weight: 4,
      opacity: 0.82
    }).addTo(map);

    // Keep Leaflet sizing correct after Qt resizes the native WebView2 container.
    window.addEventListener('resize', function () {
      if (map) map.invalidateSize();
    });
  }

  function currentPoint(data) {
    if (!data.online || data.valid !== true) return null;
    if (!coordValid(data.latitude, data.longitude)) return null;
    return [data.latitude, data.longitude];
  }

  function lastValidPoint(data) {
    if (!data.has_last_valid) return null;
    if (!coordValid(data.last_valid_latitude, data.last_valid_longitude)) return null;
    return [data.last_valid_latitude, data.last_valid_longitude];
  }

  function renderPosition(data) {
    var point = currentPoint(data);
    if (point) {
      if (!currentMarker) {
        currentMarker = L.marker(point, { title: '当前有效位置' }).addTo(map);
      } else {
        currentMarker.setLatLng(point);
      }
      currentMarker.bindTooltip('当前有效位置', { direction: 'top', offset: [0, -28] });
      if (historyMarker) {
        map.removeLayer(historyMarker);
        historyMarker = null;
      }
    } else {
      if (currentMarker) {
        map.removeLayer(currentMarker);
        currentMarker = null;
      }
      var historyPoint = lastValidPoint(data);
      if (historyPoint) {
        if (!historyMarker) {
          historyMarker = L.circleMarker(historyPoint, {
            radius: 8,
            color: '#475569',
            weight: 2,
            fillColor: '#94a3b8',
            fillOpacity: 0.9
          }).addTo(map);
        } else {
          historyMarker.setLatLng(historyPoint);
        }
        var historyLabel = '上次有效位置（历史）';
        if (data.last_valid_at) historyLabel += '\n' + data.last_valid_at;
        historyMarker.bindTooltip(historyLabel, { direction: 'top', offset: [0, -8] });
      } else if (historyMarker) {
        map.removeLayer(historyMarker);
        historyMarker = null;
      }
    }
  }

  function collectBounds() {
    var bounds = L.latLngBounds([]);
    var current = currentPoint(state);
    if (current) bounds.extend(current);
    var history = lastValidPoint(state);
    if (history) bounds.extend(history);
    if (state.track && state.track.length) {
      for (var i = 0; i < state.track.length; ++i) {
        var p = state.track[i];
        if (p && coordValid(p.latitude, p.longitude)) {
          bounds.extend([p.latitude, p.longitude]);
        }
      }
    }
    return bounds;
  }

  function fitToData() {
    if (!map) return;
    var bounds = collectBounds();
    if (bounds.isValid()) {
      if (bounds.getNorthEast().equals(bounds.getSouthWest())) {
        map.setView(bounds.getCenter(), 16, { animate: false });
      } else {
        map.fitBounds(bounds.pad(0.18), { maxZoom: 17, animate: false });
      }
      hasFitted = true;
    }
  }

  function setTrack(points, fit) {
    if (!polyline) return;
    var latlngs = [];
    if (Array.isArray(points)) {
      for (var i = 0; i < points.length; ++i) {
        var p = points[i];
        if (p && coordValid(p.latitude, p.longitude)) {
          latlngs.push([p.latitude, p.longitude]);
        }
      }
    }
    polyline.setLatLngs(latlngs);
    state.track = Array.isArray(points) ? points : [];
    if (fit || (!hasFitted && latlngs.length)) {
      fitToData();
    }
  }

  function renderState(message) {
    if (!message || typeof message !== 'object') return;
    state.device_id = message.device_id || state.device_id;
    state.online = message.online === true;
    state.fix_status = message.fix_status || state.fix_status;
    state.fix_status_text = message.fix_status_text || '';
    state.valid = message.valid === true;
    if (state.valid && coordValid(message.latitude, message.longitude)) {
      state.latitude = message.latitude;
      state.longitude = message.longitude;
    } else {
      state.valid = false;
      delete state.latitude;
      delete state.longitude;
    }
    state.has_last_valid = message.has_last_valid === true;
    if (state.has_last_valid && coordValid(message.last_valid_latitude, message.last_valid_longitude)) {
      state.last_valid_latitude = message.last_valid_latitude;
      state.last_valid_longitude = message.last_valid_longitude;
      state.last_valid_at = message.last_valid_at || '';
    } else {
      state.has_last_valid = false;
      delete state.last_valid_latitude;
      delete state.last_valid_longitude;
      delete state.last_valid_at;
    }
    state.last_error = message.last_error || '';
    updateStatus(state);
    renderPosition(state);
    if (!hasFitted && (currentPoint(state) || lastValidPoint(state))) {
      fitToData();
    }
  }

  function handleMessage(message) {
    if (!message || typeof message !== 'object') return;
    if (message.type === 'gpsState') {
      renderState(message);
      if (Array.isArray(message.track)) {
        setTrack(message.track, false);
      }
      if (!hasFitted) fitToData();
    } else if (message.type === 'gpsUpdate') {
      renderState(message);
    } else if (message.type === 'track') {
      setTrack(message.track || [], message.fit === true);
    } else if (message.type === 'fitTrack') {
      fitToData();
    } else if (message.type === 'goCurrent') {
      var p = currentPoint(state) || lastValidPoint(state);
      if (p && map) map.setView(p, 16, { animate: false });
    }
  }

  function onQtMessage(event) {
    handleMessage(event && event.data);
  }

  initMap();
  updateStatus(state);

  if (window.chrome && window.chrome.webview) {
    window.chrome.webview.addEventListener('message', onQtMessage);
  }

  // Tell Qt the map is ready; Qt then pushes the latest cached snapshot + track.
  postToQt({ type: 'mapReady', href: window.location.href });
})();
