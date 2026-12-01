import React, { useEffect, useMemo, useState } from 'react';
import { PandaViewport3D } from './components/PandaViewport3D';
import { BenchmarkCharts } from './components/BenchmarkCharts';
import { RosbridgeClient } from './services/rosbridge';
import {
  BenchmarkResultMsg,
  ConnectionStatus,
  IKResultMsg,
  JointStateMsg,
  PANDA_Q_HOME,
  PANDA_Q_MAX,
  PANDA_Q_MIN,
  PoseStampedMsg,
  SOLVER_OPTIONS,
  SolverBenchmarkStat,
} from './types/ros';
import { quatToRpy, rpyToQuat } from './utils/orientation';

export const App: React.FC = () => {
  const client = useMemo(() => new RosbridgeClient('ws://localhost:9090'), []);
  const [wsUrl, setWsUrl] = useState('ws://localhost:9090');
  const [connStatus, setConnStatus] = useState<ConnectionStatus>('disconnected');

  // Robot state from MuJoCo
  const [joints, setJoints] = useState<number[]>(PANDA_Q_HOME);
  const [achievedPos, setAchievedPos] = useState<[number, number, number]>([0.307, 0.0, 0.487]);
  const [achievedQuat, setAchievedQuat] = useState<[number, number, number, number]>([1, 0, 0, 0]);

  // Target pose state (XYZ + RPY + Quaternion)
  const [targetPos, setTargetPos] = useState<[number, number, number]>([0.38, 0.14, 0.42]);
  const [targetRpy, setTargetRpy] = useState<[number, number, number]>([Math.PI, 0, 0]);
  const [targetQuat, setTargetQuat] = useState<[number, number, number, number]>(() =>
    rpyToQuat(Math.PI, 0, 0)
  );
  const [orientMode, setOrientMode] = useState<'rpy' | 'quat'>('rpy');

  // Solver & trajectory controls
  const [solver, setSolver] = useState<string>('levenberg_marquardt');
  const [profile, setProfile] = useState<'cubic' | 'quintic'>('quintic');
  const [ikResult, setIkResult] = useState<IKResultMsg | null>(null);
  const [benchStats, setBenchStats] = useState<SolverBenchmarkStat[]>([]);
  const [benchIpcMs, setBenchIpcMs] = useState<number | undefined>(undefined);
  const [benchRunning, setBenchRunning] = useState(false);

  useEffect(() => {
    const unsubStatus = client.onStatusChange(setConnStatus);
    client.connect(wsUrl);

    const unsubJoints = client.subscribe('/joint_states', 'sensor_msgs/JointState', (msg: JointStateMsg) => {
      if (Array.isArray(msg.position) && msg.position.length >= 7) {
        setJoints(msg.position.slice(0, 7));
      }
    });

    const unsubEe = client.subscribe('/panda/ee_pose', 'geometry_msgs/PoseStamped', (msg: PoseStampedMsg) => {
      if (msg?.pose) {
        const p = msg.pose.position;
        const o = msg.pose.orientation;
        setAchievedPos([p.x, p.y, p.z]);
        setAchievedQuat([o.x, o.y, o.z, o.w]);
      }
    });

    const unsubIk = client.subscribe('/panda/ik_result', 'std_msgs/String', (msg: { data: string }) => {
      try {
        const parsed: IKResultMsg = JSON.parse(msg.data);
        setIkResult(parsed);
      } catch {
        // Ignore parse error
      }
    });

    const unsubBench = client.subscribe('/panda/benchmark_result', 'std_msgs/String', (msg: { data: string }) => {
      setBenchRunning(false);
      try {
        const parsed: BenchmarkResultMsg = JSON.parse(msg.data);
        if (parsed.ok && parsed.results) {
          setBenchStats(parsed.results);
          setBenchIpcMs(parsed.ipc_roundtrip_ms);
        }
      } catch {
        // Ignore
      }
    });

    return () => {
      unsubStatus();
      unsubJoints();
      unsubEe();
      unsubIk();
      unsubBench();
      client.disconnect();
    };
  }, [client]);

  const updateFromRpy = (idx: number, val: number) => {
    const next: [number, number, number] = [...targetRpy] as [number, number, number];
    next[idx] = val;
    setTargetRpy(next);
    setTargetQuat(rpyToQuat(next[0], next[1], next[2]));
  };

  const updateFromQuat = (idx: number, val: number) => {
    const next: [number, number, number, number] = [...targetQuat] as [number, number, number, number];
    next[idx] = val;
    setTargetQuat(next);
    const norm = Math.hypot(next[0], next[1], next[2], next[3]);
    if (norm > 1e-6) {
      setTargetRpy(quatToRpy(next[0] / norm, next[1] / norm, next[2] / norm, next[3] / norm));
    }
  };

  const handleTargetGizmoChange = (
    pos: [number, number, number],
    quat: [number, number, number, number]
  ) => {
    setTargetPos(pos);
    setTargetQuat(quat);
    setTargetRpy(quatToRpy(quat[0], quat[1], quat[2], quat[3]));
  };

  const handleSolveIK = () => {
    const norm = Math.hypot(...targetQuat) || 1;
    const qNorm = targetQuat.map((v) => v / norm);
    client.publish('/panda/ik_request', 'std_msgs/String', {
      data: JSON.stringify({
        solver,
        target_pos: targetPos,
        target_quat_xyzw: qNorm,
        use_tcp: true,
        execute: false,
      }),
    });
  };

  const handleExecuteTrajectory = () => {
    if (!ikResult?.success || !ikResult?.within_limits || !ikResult.q) return;
    client.publish('/panda/joint_trajectory_cmd', 'std_msgs/String', {
      data: JSON.stringify({
        q_goal: ikResult.q,
        profile,
      }),
    });
  };

  const handleResetRobot = () => {
    client.publish('/panda/reset_cmd', 'std_msgs/Empty', {});
    setIkResult(null);
  };

  const handleRunBenchmark = (numTasks: number) => {
    setBenchRunning(true);
    client.publish('/panda/benchmark_request', 'std_msgs/String', {
      data: JSON.stringify({ num_tasks: numTasks, seed: 42, use_tcp: true }),
    });
  };

  const statusColor =
    connStatus === 'connected' ? '#16a34a' : connStatus === 'connecting' ? '#d97706' : '#dc2626';

  return (
    <div
      style={{
        height: '100vh',
        display: 'flex',
        flexDirection: 'column',
        background: '#f1f5f9',
        color: '#0f172a',
        padding: '10px 14px',
        boxSizing: 'border-box',
        overflow: 'hidden',
      }}
    >
      {/* Compact Header */}
      <header
        style={{
          display: 'flex',
          justifyContent: 'space-between',
          alignItems: 'center',
          marginBottom: 10,
          flexShrink: 0,
          flexWrap: 'wrap',
          gap: 8,
        }}
      >
        <div>
          <h1 style={{ margin: 0, fontSize: 18, color: '#0f172a', fontWeight: 700 }}>
            Franka Emika Panda 7-DOF IK Benchmarking &amp; MuJoCo Visualization
          </h1>
          <div style={{ fontSize: 11, color: '#64748b', marginTop: 1 }}>
            C++17 IK Core &bull; ZeroMQ IPC &bull; ROS 2 Humble &bull; MuJoCo Physics &bull; Three.js
          </div>
        </div>

        <div style={{ display: 'flex', alignItems: 'center', gap: 8 }}>
          <span
            style={{
              display: 'inline-flex',
              alignItems: 'center',
              gap: 6,
              background: '#ffffff',
              border: '1px solid #cbd5e1',
              padding: '5px 10px',
              borderRadius: 20,
              fontSize: 12,
              color: '#334155',
            }}
          >
            <span style={{ width: 9, height: 9, borderRadius: '50%', background: statusColor }} />
            ROS/WS: <strong style={{ textTransform: 'capitalize' }}>{connStatus}</strong>
          </span>
          <input
            value={wsUrl}
            onChange={(e) => setWsUrl(e.target.value)}
            style={{ ...inputStyle, width: 165, background: '#ffffff' }}
          />
          <button
            onClick={() => client.connect(wsUrl)}
            style={{ ...btnStyle, background: '#ffffff', color: '#334155', border: '1px solid #cbd5e1' }}
          >
            Reconnect
          </button>
        </div>
      </header>

      {/* Main Split Area: Full-height 3D Viewport on Left + Scrollable Controls/Benchmarks on Right */}
      <div
        style={{
          flex: 1,
          minHeight: 0,
          display: 'grid',
          gridTemplateColumns: 'minmax(440px, 1.45fr) minmax(380px, 1fr)',
          gap: 12,
        }}
      >
        {/* Left Column: Full Top-to-Bottom 3D Viewport */}
        <div
          style={{
            ...cardStyle,
            padding: 10,
            height: '100%',
            boxSizing: 'border-box',
            display: 'flex',
            flexDirection: 'column',
            minHeight: 0,
          }}
        >
          <div style={{ display: 'flex', justifyContent: 'space-between', fontSize: 12, color: '#475569', marginBottom: 6, flexShrink: 0 }}>
            <span style={{ fontWeight: 600 }}>3D Panda Visualization (Live MuJoCo /joint_states)</span>
            <span>
              <span style={{ color: '#ca8a04', fontWeight: 600 }}>&bull; Target Frame</span> &nbsp;|&nbsp;{' '}
              <span style={{ color: '#0891b2', fontWeight: 600 }}>&bull; Achieved TCP</span>
            </span>
          </div>
          <PandaViewport3D
            jointPositions={joints}
            targetPos={targetPos}
            targetQuat={targetQuat}
            achievedPos={achievedPos}
            achievedQuat={achievedQuat}
            onTargetChange={handleTargetGizmoChange}
          />
        </div>

        {/* Right Column: Scrollable Controls, Metrics, Joint States, Benchmarks */}
        <div
          style={{
            height: '100%',
            overflowY: 'auto',
            display: 'flex',
            flexDirection: 'column',
            gap: 12,
            paddingRight: 2,
          }}
        >
          {/* Target & Solver Control */}
          <div style={cardStyle}>
            <h3 style={cardTitleStyle}>Target Pose &amp; IK Solver</h3>

            <div style={{ display: 'grid', gridTemplateColumns: 'repeat(3, 1fr)', gap: 8, marginBottom: 10 }}>
              {(['X (m)', 'Y (m)', 'Z (m)'] as const).map((lbl, i) => (
                <label key={lbl} style={labelStyle}>
                  {lbl}
                  <input
                    type="number"
                    step="0.02"
                    value={Number(targetPos[i].toFixed(4))}
                    onChange={(e) => {
                      const next: [number, number, number] = [...targetPos] as [number, number, number];
                      next[i] = Number(e.target.value);
                      setTargetPos(next);
                    }}
                    style={inputStyle}
                  />
                </label>
              ))}
            </div>

            <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', marginBottom: 6 }}>
              <span style={{ fontSize: 12, color: '#475569', fontWeight: 500 }}>Orientation Input</span>
              <div style={{ display: 'flex', gap: 6 }}>
                <button
                  onClick={() => setOrientMode('rpy')}
                  style={{
                    ...tabBtnStyle,
                    background: orientMode === 'rpy' ? '#eff6ff' : '#f8fafc',
                    color: orientMode === 'rpy' ? '#1d4ed8' : '#475569',
                    borderColor: orientMode === 'rpy' ? '#93c5fd' : '#cbd5e1',
                  }}
                >
                  RPY (rad)
                </button>
                <button
                  onClick={() => setOrientMode('quat')}
                  style={{
                    ...tabBtnStyle,
                    background: orientMode === 'quat' ? '#eff6ff' : '#f8fafc',
                    color: orientMode === 'quat' ? '#1d4ed8' : '#475569',
                    borderColor: orientMode === 'quat' ? '#93c5fd' : '#cbd5e1',
                  }}
                >
                  Quaternion (xyzw)
                </button>
              </div>
            </div>

            {orientMode === 'rpy' ? (
              <div style={{ display: 'grid', gridTemplateColumns: 'repeat(3, 1fr)', gap: 8, marginBottom: 12 }}>
                {(['Roll', 'Pitch', 'Yaw'] as const).map((lbl, i) => (
                  <label key={lbl} style={labelStyle}>
                    {lbl}
                    <input
                      type="number"
                      step="0.05"
                      value={Number(targetRpy[i].toFixed(4))}
                      onChange={(e) => updateFromRpy(i, Number(e.target.value))}
                      style={inputStyle}
                    />
                  </label>
                ))}
              </div>
            ) : (
              <div style={{ display: 'grid', gridTemplateColumns: 'repeat(4, 1fr)', gap: 8, marginBottom: 12 }}>
                {(['qx', 'qy', 'qz', 'qw'] as const).map((lbl, i) => (
                  <label key={lbl} style={labelStyle}>
                    {lbl}
                    <input
                      type="number"
                      step="0.05"
                      value={Number(targetQuat[i].toFixed(4))}
                      onChange={(e) => updateFromQuat(i, Number(e.target.value))}
                      style={inputStyle}
                    />
                  </label>
                ))}
              </div>
            )}

            <div style={{ display: 'grid', gridTemplateColumns: '1.5fr 1fr', gap: 8, marginBottom: 12 }}>
              <label style={labelStyle}>
                IK Algorithm
                <select
                  value={solver}
                  onChange={(e) => {
                    setSolver(e.target.value);
                    client.publish('/panda/solver_select', 'std_msgs/String', { data: e.target.value });
                  }}
                  style={inputStyle}
                >
                  {SOLVER_OPTIONS.map((opt) => (
                    <option key={opt.id} value={opt.id}>
                      {opt.label}
                    </option>
                  ))}
                </select>
              </label>

              <label style={labelStyle}>
                Trajectory Profile
                <select
                  value={profile}
                  onChange={(e) => setProfile(e.target.value as 'cubic' | 'quintic')}
                  style={inputStyle}
                >
                  <option value="quintic">Quintic (Smooth)</option>
                  <option value="cubic">Cubic</option>
                </select>
              </label>
            </div>

            <div style={{ display: 'flex', gap: 8, flexWrap: 'wrap' }}>
              <button onClick={handleSolveIK} style={{ ...btnStyle, background: '#2563eb', flex: 1 }}>
                Solve IK
              </button>
              <button
                onClick={handleExecuteTrajectory}
                disabled={!ikResult?.success || !ikResult?.within_limits}
                style={{
                  ...btnStyle,
                  background: ikResult?.success && ikResult?.within_limits ? '#16a34a' : '#cbd5e1',
                  color: ikResult?.success && ikResult?.within_limits ? '#ffffff' : '#64748b',
                  flex: 1,
                  cursor: ikResult?.success && ikResult?.within_limits ? 'pointer' : 'not-allowed',
                }}
              >
                Execute Trajectory
              </button>
              <button onClick={handleResetRobot} style={{ ...btnStyle, background: '#dc2626' }}>
                Reset Robot
              </button>
            </div>
          </div>

          {/* IK Result & Metrics */}
          <div style={cardStyle}>
            <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', marginBottom: 10 }}>
              <h3 style={{ ...cardTitleStyle, margin: 0 }}>IK Solver Result</h3>
              {ikResult && (
                <span
                  style={{
                    padding: '3px 10px',
                    borderRadius: 12,
                    fontSize: 11,
                    fontWeight: 700,
                    background: ikResult.success ? '#dcfce7' : '#fee2e2',
                    color: ikResult.success ? '#15803d' : '#b91c1c',
                  }}
                >
                  {ikResult.success ? 'SUCCESS' : `FAILED (${ikResult.message ?? 'error'})`}
                </span>
              )}
            </div>

            {ikResult ? (
              <div style={{ display: 'grid', gridTemplateColumns: 'repeat(3, 1fr)', gap: 8, fontSize: 12 }}>
                <MetricBox label="Solve Time" value={`${(ikResult.computation_time_ms ?? 0).toFixed(4)} ms`} />
                <MetricBox label="Iterations" value={`${ikResult.iterations ?? 0}`} />
                <MetricBox label="IPC Roundtrip" value={`${(ikResult.ipc_roundtrip_ms ?? 0).toFixed(2)} ms`} />
                <MetricBox label="Pos Error" value={`${((ikResult.pos_error ?? 0) * 1000).toFixed(4)} mm`} />
                <MetricBox label="Rot Error" value={`${(ikResult.rot_error ?? 0).toFixed(5)} rad`} />
                <MetricBox label="Manipulability" value={`${(ikResult.manipulability ?? 0).toFixed(4)}`} />
              </div>
            ) : (
              <div style={{ fontSize: 12, color: '#64748b' }}>No IK solution computed yet.</div>
            )}
          </div>

          {/* Target vs Achieved Pose */}
          <div style={cardStyle}>
            <h3 style={cardTitleStyle}>Target vs Achieved TCP Pose</h3>
            <div style={{ display: 'grid', gridTemplateColumns: '1fr 1fr', gap: 10, fontSize: 11, fontFamily: 'monospace' }}>
              <div style={{ background: '#f8fafc', border: '1px solid #e2e8f0', padding: 8, borderRadius: 6, color: '#334155' }}>
                <div style={{ color: '#ca8a04', fontWeight: 700, marginBottom: 4 }}>Target Pose</div>
                <div>Pos: [{targetPos.map((v) => v.toFixed(4)).join(', ')}]</div>
                <div>Quat: [{targetQuat.map((v) => v.toFixed(3)).join(', ')}]</div>
              </div>
              <div style={{ background: '#f8fafc', border: '1px solid #e2e8f0', padding: 8, borderRadius: 6, color: '#334155' }}>
                <div style={{ color: '#0891b2', fontWeight: 700, marginBottom: 4 }}>Achieved (MuJoCo)</div>
                <div>Pos: [{achievedPos.map((v) => v.toFixed(4)).join(', ')}]</div>
                <div>Quat: [{achievedQuat.map((v) => v.toFixed(3)).join(', ')}]</div>
              </div>
            </div>
          </div>

          {/* Current Joint Positions */}
          <div style={cardStyle}>
            <h3 style={cardTitleStyle}>Current Joint Positions (MuJoCo /joint_states)</h3>
            <div style={{ display: 'flex', flexDirection: 'column', gap: 6 }}>
              {joints.map((q, i) => {
                const pct = Math.min(100, Math.max(0, ((q - PANDA_Q_MIN[i]) / (PANDA_Q_MAX[i] - PANDA_Q_MIN[i])) * 100));
                return (
                  <div key={i} style={{ display: 'grid', gridTemplateColumns: '38px 1fr 78px', alignItems: 'center', gap: 8, fontSize: 12 }}>
                    <span style={{ color: '#475569', fontFamily: 'monospace', fontWeight: 600 }}>J{i + 1}</span>
                    <div style={{ background: '#e2e8f0', height: 8, borderRadius: 4, overflow: 'hidden' }}>
                      <div style={{ width: `${pct}%`, height: '100%', background: '#2563eb' }} />
                    </div>
                    <span style={{ textAlign: 'right', fontFamily: 'monospace', color: '#0f172a' }}>
                      {q.toFixed(4)} rad
                    </span>
                  </div>
                );
              })}
            </div>
          </div>

          {/* Benchmark Comparison */}
          <BenchmarkCharts
            stats={benchStats}
            isRunning={benchRunning}
            ipcMs={benchIpcMs}
            onRunBenchmark={handleRunBenchmark}
          />
        </div>
      </div>
    </div>
  );
};

const MetricBox: React.FC<{ label: string; value: string }> = ({ label, value }) => (
  <div style={{ background: '#f8fafc', padding: '7px 9px', borderRadius: 6, border: '1px solid #e2e8f0' }}>
    <div style={{ fontSize: 10, color: '#64748b' }}>{label}</div>
    <div style={{ fontSize: 13, fontWeight: 600, color: '#0f172a', fontFamily: 'monospace', marginTop: 2 }}>{value}</div>
  </div>
);

const cardStyle: React.CSSProperties = {
  background: '#ffffff',
  border: '1px solid #e2e8f0',
  borderRadius: 10,
  padding: 14,
  boxShadow: '0 1px 3px rgba(15, 23, 42, 0.05)',
};

const cardTitleStyle: React.CSSProperties = {
  margin: '0 0 10px 0',
  fontSize: 14,
  color: '#0f172a',
};

const labelStyle: React.CSSProperties = {
  display: 'flex',
  flexDirection: 'column',
  gap: 4,
  fontSize: 11,
  color: '#475569',
  fontWeight: 500,
};

const inputStyle: React.CSSProperties = {
  background: '#f8fafc',
  border: '1px solid #cbd5e1',
  borderRadius: 6,
  color: '#0f172a',
  padding: '6px 8px',
  fontSize: 12,
  width: '100%',
  boxSizing: 'border-box',
};

const btnStyle: React.CSSProperties = {
  border: 'none',
  borderRadius: 6,
  color: '#fff',
  padding: '8px 12px',
  fontSize: 12,
  fontWeight: 600,
  cursor: 'pointer',
};

const tabBtnStyle: React.CSSProperties = {
  padding: '3px 9px',
  fontSize: 11,
  fontWeight: 500,
  borderRadius: 5,
  border: '1px solid #cbd5e1',
  cursor: 'pointer',
};
