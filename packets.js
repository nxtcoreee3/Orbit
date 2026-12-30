// Messages for Orbit, 20 bytes at most, little-endian. The other half is Firmware/src/phonepkt.h.
const clamp = (v, lo, hi) => Number.isFinite(v) ? Math.max(lo, Math.min(hi, Math.round(v))) : 0;
const maybe = (v, scale) => v == null || !Number.isFinite(v) || v < 0 ? 0xFFFF : Math.min(65534, Math.round(v * scale));

export function gps({lat, lon, altitude, accuracy, speed, course}) {
  const d = new DataView(new ArrayBuffer(18));
  d.setUint8(0, 1);
  d.setInt32(2, clamp(lat * 1e7, -900000000, 900000000), true); d.setInt32(6, clamp(lon * 1e7, -1800000000, 1800000000), true);
  d.setInt16(10, clamp(altitude, -32768, 32767), true);
  d.setUint16(12, maybe(accuracy, 10), true); d.setUint16(14, maybe(speed, 100), true); d.setUint16(16, maybe(course, 100), true);
  return d;
}

// accel in g pointing the way gravity pulls, gyro in degrees per second, quaternion [w, x, y, z] turns phone directions into world directions
export function motion({accel, gyro, quaternion}) {
  const d = new DataView(new ArrayBuffer(20)), sign = quaternion[0] < 0 ? -1 : 1;
  d.setUint8(0, 2);
  for (let i = 0; i < 3; i++) {
    d.setInt16(2 + i * 2, clamp(accel[i] * 1000, -32768, 32767), true);
    d.setInt16(8 + i * 2, clamp(gyro[i] * 10, -32768, 32767), true);
    d.setInt16(14 + i * 2, clamp(quaternion[i + 1] * sign * 32767, -32767, 32767), true);
  }
  return d;
}

export function info({battery, pressure, climbed, heading, steps, utcMinutes, epoch}) {
  const d = new DataView(new ArrayBuffer(18));
  d.setUint8(0, 3); d.setUint8(1, battery == null || battery < 0 ? 255 : clamp(battery, 0, 100));
  d.setUint16(2, clamp(pressure * 10, 0, 65535), true); d.setInt16(4, clamp(climbed * 10, -32768, 32767), true); d.setUint16(6, maybe(heading, 10), true);
  d.setUint32(8, clamp(steps, 0, 4294967295), true); d.setInt16(12, clamp(utcMinutes, -32768, 32767), true); d.setUint32(14, clamp(epoch, 0, 4294967295), true);
  return d;
}

// alpha, beta, gamma from the browser (degrees), turned Z, then X, then Y
export function quaternion(alpha, beta, gamma) {
  const h = Math.PI / 360, [cz, cx, cy] = [alpha, beta, gamma].map(v => Math.cos(v * h)), [sz, sx, sy] = [alpha, beta, gamma].map(v => Math.sin(v * h));
  return [cz * cx * cy - sz * sx * sy, cz * sx * cy - sz * cx * sy, cz * cx * sy + sz * sx * cy, cz * sx * sy + sz * cx * cy];
}
// Compass direction of the phone's top edge; held upright, of its back.
export function headingOf([w, x, y, z]) {
  const east = 2 * (x * y - w * z) - 2 * (x * z + w * y), north = 1 - 2 * (x * x + z * z) - 2 * (y * z - w * x);
  return (Math.atan2(east, north) * 180 / Math.PI + 360) % 360;
}
