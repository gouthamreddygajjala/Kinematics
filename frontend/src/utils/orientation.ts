import * as THREE from 'three';

/**
 * Convert extrinsic XYZ RPY [roll, pitch, yaw] (rad) to [x, y, z, w] quaternion.
 * Extrinsic XYZ == intrinsic ZYX in Three.js ('ZYX').
 */
export function rpyToQuat(roll: number, pitch: number, yaw: number): [number, number, number, number] {
  const euler = new THREE.Euler(roll, pitch, yaw, 'ZYX');
  const q = new THREE.Quaternion().setFromEuler(euler);
  q.normalize();
  if (q.w < 0) {
    q.set(-q.x, -q.y, -q.z, -q.w);
  }
  return [q.x, q.y, q.z, q.w];
}

/**
 * Convert [x, y, z, w] quaternion to extrinsic XYZ RPY [roll, pitch, yaw] (rad).
 */
export function quatToRpy(x: number, y: number, z: number, w: number): [number, number, number] {
  const q = new THREE.Quaternion(x, y, z, w).normalize();
  const euler = new THREE.Euler().setFromQuaternion(q, 'ZYX');
  return [euler.x, euler.y, euler.z];
}
