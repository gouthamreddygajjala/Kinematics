import React, { useEffect, useRef, useState } from 'react';
import * as THREE from 'three';
import { OrbitControls } from 'three/examples/jsm/controls/OrbitControls.js';
import { TransformControls } from 'three/examples/jsm/controls/TransformControls.js';
import { ColladaLoader } from 'three/examples/jsm/loaders/ColladaLoader.js';

interface PandaViewport3DProps {
  jointPositions: number[];
  targetPos: [number, number, number];
  targetQuat: [number, number, number, number];
  achievedPos: [number, number, number];
  achievedQuat: [number, number, number, number];
  onTargetChange?: (pos: [number, number, number], quat: [number, number, number, number]) => void;
}

function createAxisTriad(length = 0.09, radius = 0.003): THREE.Group {
  const group = new THREE.Group();
  const makeAxis = (color: number, dir: THREE.Vector3) => {
    const geom = new THREE.CylinderGeometry(radius, radius, length, 10);
    const mat = new THREE.MeshStandardMaterial({ color, roughness: 0.3, metalness: 0.2 });
    const mesh = new THREE.Mesh(geom, mat);
    mesh.position.copy(dir.clone().multiplyScalar(length * 0.5));
    mesh.quaternion.setFromUnitVectors(new THREE.Vector3(0, 1, 0), dir);
    return mesh;
  };
  group.add(makeAxis(0xef4444, new THREE.Vector3(1, 0, 0))); // X red
  group.add(makeAxis(0x22c55e, new THREE.Vector3(0, 1, 0))); // Y green
  group.add(makeAxis(0x3b82f6, new THREE.Vector3(0, 0, 1))); // Z blue
  return group;
}

function loadColladaMesh(
  loader: ColladaLoader,
  url: string,
  parent: THREE.Object3D,
  onLoaded?: (obj: THREE.Object3D) => void
): void {
  loader.load(
    url,
    (collada) => {
      const root = collada.scene;
      // ColladaLoader rotates Z_UP models by -pi/2 around X for Three.js Y-up;
      // our scene uses Z-up (camera.up = (0,0,1)), so reset rotation to identity.
      root.rotation.set(0, 0, 0);
      root.traverse((child) => {
        if ((child as THREE.Mesh).isMesh) {
          child.castShadow = true;
          child.receiveShadow = true;
        }
      });
      if (onLoaded) onLoaded(root);
      parent.add(root);
    },
    undefined,
    (err) => {
      console.warn(`Failed to load Panda mesh ${url}:`, err);
    }
  );
}

export const PandaViewport3D: React.FC<PandaViewport3DProps> = ({
  jointPositions,
  targetPos,
  targetQuat,
  achievedPos,
  achievedQuat,
  onTargetChange,
}) => {
  const containerRef = useRef<HTMLDivElement>(null);
  const jointGroupsRef = useRef<THREE.Group[]>([]);
  const targetMarkerRef = useRef<THREE.Group | null>(null);
  const achievedMarkerRef = useRef<THREE.Group | null>(null);
  const transformControlsRef = useRef<TransformControls | null>(null);
  const isDraggingRef = useRef(false);
  const onTargetChangeRef = useRef(onTargetChange);
  onTargetChangeRef.current = onTargetChange;

  const [gizmoMode, setGizmoMode] = useState<'translate' | 'rotate'>('translate');

  useEffect(() => {
    const container = containerRef.current;
    if (!container) return;

    const scene = new THREE.Scene();
    scene.background = new THREE.Color(0xe8eef5);

    const camera = new THREE.PerspectiveCamera(
      45,
      container.clientWidth / Math.max(container.clientHeight, 1),
      0.01,
      20
    );
    camera.up.set(0, 0, 1); // ROS/MuJoCo Z-up
    camera.position.set(1.15, -1.05, 0.95);

    const renderer = new THREE.WebGLRenderer({ antialias: true });
    renderer.setPixelRatio(window.devicePixelRatio);
    renderer.setSize(container.clientWidth, container.clientHeight);
    renderer.shadowMap.enabled = true;
    container.appendChild(renderer.domElement);

    const orbit = new OrbitControls(camera, renderer.domElement);
    orbit.target.set(0.15, 0.0, 0.45);
    orbit.enableDamping = true;
    orbit.update();

    // Lighting
    scene.add(new THREE.AmbientLight(0xffffff, 0.65));
    const dirLight = new THREE.DirectionalLight(0xffffff, 1.15);
    dirLight.position.set(1.5, 1.5, 2.5);
    dirLight.castShadow = true;
    scene.add(dirLight);
    const fillLight = new THREE.DirectionalLight(0xcbd5e1, 0.45);
    fillLight.position.set(-1.5, -1.2, 1.0);
    scene.add(fillLight);

    // Z-up ground grid
    const grid = new THREE.GridHelper(2.4, 24, 0x94a3b8, 0xcbd5e1);
    grid.rotation.x = Math.PI / 2;
    scene.add(grid);

    // Base world triad
    scene.add(createAxisTriad(0.16, 0.004));

    // Exact URDF kinematic hierarchy with official Franka Panda .dae meshes
    const loader = new ColladaLoader();
    const link0 = new THREE.Group();
    scene.add(link0);
    loadColladaMesh(loader, '/meshes/panda/link0.dae', link0);

    const urdfJoints: Array<{ pos: [number, number, number]; roll: number; mesh: string }> = [
      { pos: [0, 0, 0.333], roll: 0, mesh: '/meshes/panda/link1.dae' },
      { pos: [0, 0, 0], roll: -Math.PI / 2, mesh: '/meshes/panda/link2.dae' },
      { pos: [0, -0.316, 0], roll: Math.PI / 2, mesh: '/meshes/panda/link3.dae' },
      { pos: [0.0825, 0, 0], roll: Math.PI / 2, mesh: '/meshes/panda/link4.dae' },
      { pos: [-0.0825, 0.384, 0], roll: -Math.PI / 2, mesh: '/meshes/panda/link5.dae' },
      { pos: [0, 0, 0], roll: Math.PI / 2, mesh: '/meshes/panda/link6.dae' },
      { pos: [0.088, 0, 0], roll: Math.PI / 2, mesh: '/meshes/panda/link7.dae' },
    ];

    const jointGroups: THREE.Group[] = [];
    let parent: THREE.Object3D = link0;

    urdfJoints.forEach((j, idx) => {
      const originGroup = new THREE.Group();
      originGroup.position.set(...j.pos);
      originGroup.rotation.x = j.roll;
      parent.add(originGroup);

      const rotGroup = new THREE.Group();
      originGroup.add(rotGroup);
      jointGroups.push(rotGroup);

      loadColladaMesh(loader, j.mesh, rotGroup);

      if (idx === 6) {
        // Flange (link8 at z=0.107) -> Panda hand (rotated -pi/4 about Z) + fingers
        const handGroup = new THREE.Group();
        handGroup.position.set(0, 0, 0.107);
        handGroup.rotation.z = -Math.PI / 4;
        rotGroup.add(handGroup);
        loadColladaMesh(loader, '/meshes/panda/hand.dae', handGroup);

        const leftFinger = new THREE.Group();
        leftFinger.position.set(0, 0.03, 0.0584);
        handGroup.add(leftFinger);
        loadColladaMesh(loader, '/meshes/panda/finger.dae', leftFinger);

        const rightFinger = new THREE.Group();
        rightFinger.position.set(0, -0.03, 0.0584);
        rightFinger.rotation.z = Math.PI;
        handGroup.add(rightFinger);
        loadColladaMesh(loader, '/meshes/panda/finger.dae', rightFinger);
      }

      parent = rotGroup;
    });

    jointGroupsRef.current = jointGroups;

    // Interactive target pose marker (yellow sphere + RGB triad)
    const targetGroup = createAxisTriad(0.11, 0.0035);
    targetGroup.add(
      new THREE.Mesh(
        new THREE.SphereGeometry(0.015, 16, 16),
        new THREE.MeshBasicMaterial({ color: 0xfacc15, transparent: true, opacity: 0.9 })
      )
    );
    targetGroup.position.set(...targetPos);
    targetGroup.quaternion.set(...targetQuat);
    scene.add(targetGroup);
    targetMarkerRef.current = targetGroup;

    // TransformControls for interactive dragging & rotating of target marker
    const tControls = new TransformControls(camera, renderer.domElement);
    tControls.setSize(0.75);
    tControls.setMode('translate');
    tControls.attach(targetGroup);
    scene.add(tControls.getHelper());
    transformControlsRef.current = tControls;

    tControls.addEventListener('dragging-changed', (event: any) => {
      const dragging = Boolean(event.value);
      isDraggingRef.current = dragging;
      orbit.enabled = !dragging;
    });

    tControls.addEventListener('objectChange', () => {
      if (!onTargetChangeRef.current) return;
      const p = targetGroup.position;
      const q = targetGroup.quaternion.clone().normalize();
      if (q.w < 0) q.set(-q.x, -q.y, -q.z, -q.w);
      onTargetChangeRef.current([p.x, p.y, p.z], [q.x, q.y, q.z, q.w]);
    });

    // Achieved EE pose marker (cyan sphere + triad)
    const achievedGroup = createAxisTriad(0.08, 0.0025);
    achievedGroup.add(
      new THREE.Mesh(
        new THREE.SphereGeometry(0.01, 14, 14),
        new THREE.MeshBasicMaterial({ color: 0x22d3ee, transparent: true, opacity: 0.9 })
      )
    );
    scene.add(achievedGroup);
    achievedMarkerRef.current = achievedGroup;

    const onKeyDown = (e: KeyboardEvent) => {
      if (e.target instanceof HTMLInputElement || e.target instanceof HTMLSelectElement) return;
      if (e.key === 't' || e.key === 'T') setGizmoMode('translate');
      if (e.key === 'r' || e.key === 'R') setGizmoMode('rotate');
    };
    window.addEventListener('keydown', onKeyDown);

    const onResize = () => {
      if (!container) return;
      camera.aspect = container.clientWidth / Math.max(container.clientHeight, 1);
      camera.updateProjectionMatrix();
      renderer.setSize(container.clientWidth, container.clientHeight);
    };
    window.addEventListener('resize', onResize);
    const resizeObserver = new ResizeObserver(onResize);
    resizeObserver.observe(container);

    let animId = 0;
    const animate = () => {
      animId = requestAnimationFrame(animate);
      orbit.update();
      renderer.render(scene, camera);
    };
    animate();

    return () => {
      cancelAnimationFrame(animId);
      resizeObserver.disconnect();
      window.removeEventListener('resize', onResize);
      window.removeEventListener('keydown', onKeyDown);
      tControls.dispose();
      orbit.dispose();
      renderer.dispose();
      if (renderer.domElement.parentNode === container) {
        container.removeChild(renderer.domElement);
      }
    };
  }, []);

  // Sync gizmo mode
  useEffect(() => {
    transformControlsRef.current?.setMode(gizmoMode);
  }, [gizmoMode]);

  // Update joint rotations from MuJoCo /joint_states
  useEffect(() => {
    jointGroupsRef.current.forEach((grp, idx) => {
      if (idx < jointPositions.length) {
        grp.rotation.z = jointPositions[idx];
      }
    });
  }, [jointPositions]);

  // Update target marker when changed from numeric inputs (avoid fighting active drag)
  useEffect(() => {
    if (targetMarkerRef.current && !isDraggingRef.current) {
      targetMarkerRef.current.position.set(...targetPos);
      targetMarkerRef.current.quaternion.set(...targetQuat);
    }
  }, [targetPos, targetQuat]);

  useEffect(() => {
    if (achievedMarkerRef.current) {
      achievedMarkerRef.current.position.set(...achievedPos);
      achievedMarkerRef.current.quaternion.set(...achievedQuat);
    }
  }, [achievedPos, achievedQuat]);

  return (
    <div style={{ position: 'relative', width: '100%', height: '100%', flex: 1, minHeight: 0 }}>
      <div
        ref={containerRef}
        style={{
          width: '100%',
          height: '100%',
          borderRadius: '10px',
          overflow: 'hidden',
          border: '1px solid #cbd5e1',
        }}
      />
      {/* Interactive Gizmo Mode Toolbar */}
      <div
        style={{
          position: 'absolute',
          top: 12,
          left: 12,
          display: 'flex',
          gap: 6,
          background: 'rgba(255, 255, 255, 0.9)',
          padding: '5px 8px',
          borderRadius: 8,
          border: '1px solid #cbd5e1',
          boxShadow: '0 2px 6px rgba(15, 23, 42, 0.08)',
          backdropFilter: 'blur(6px)',
        }}
      >
        <button
          onClick={() => setGizmoMode('translate')}
          title="Drag target position (Shortcut: T)"
          style={{
            padding: '5px 11px',
            fontSize: 12,
            fontWeight: 600,
            borderRadius: 6,
            border: 'none',
            cursor: 'pointer',
            background: gizmoMode === 'translate' ? '#2563eb' : '#e2e8f0',
            color: gizmoMode === 'translate' ? '#fff' : '#334155',
          }}
        >
          Move (T)
        </button>
        <button
          onClick={() => setGizmoMode('rotate')}
          title="Rotate target orientation (Shortcut: R)"
          style={{
            padding: '5px 11px',
            fontSize: 12,
            fontWeight: 600,
            borderRadius: 6,
            border: 'none',
            cursor: 'pointer',
            background: gizmoMode === 'rotate' ? '#2563eb' : '#e2e8f0',
            color: gizmoMode === 'rotate' ? '#fff' : '#334155',
          }}
        >
          Rotate (R)
        </button>
      </div>
    </div>
  );
};
