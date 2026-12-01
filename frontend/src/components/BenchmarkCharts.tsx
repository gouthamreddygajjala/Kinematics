import React, { useState } from 'react';
import type { SolverBenchmarkStat } from '../types/ros';

interface BenchmarkChartsProps {
  stats: SolverBenchmarkStat[];
  isRunning: boolean;
  ipcMs?: number;
  onRunBenchmark: (numTasks: number) => void;
}

type MetricKey = 'mean_time_ms' | 'p95_time_ms' | 'success_rate' | 'mean_iterations' | 'mean_pos_error';

const METRIC_META: Record<MetricKey, { label: string; unit: string; format: (v: number) => string; color: string }> = {
  mean_time_ms: { label: 'Mean Solve Time', unit: 'ms', format: (v) => v.toFixed(3), color: '#2563eb' },
  p95_time_ms: { label: 'P95 Solve Time', unit: 'ms', format: (v) => v.toFixed(3), color: '#6366f1' },
  success_rate: { label: 'Success Rate', unit: '%', format: (v) => (v * 100).toFixed(1), color: '#10b981' },
  mean_iterations: { label: 'Mean Iterations', unit: 'iters', format: (v) => v.toFixed(1), color: '#f59e0b' },
  mean_pos_error: { label: 'Mean Position Error', unit: 'mm', format: (v) => (v * 1000).toFixed(3), color: '#ec4899' },
};

export const BenchmarkCharts: React.FC<BenchmarkChartsProps> = ({
  stats,
  isRunning,
  ipcMs,
  onRunBenchmark,
}) => {
  const [numTasks, setNumTasks] = useState(30);
  const [metric, setMetric] = useState<MetricKey>('mean_time_ms');

  const meta = METRIC_META[metric];
  const values = stats.map((s) =>
    metric === 'mean_pos_error' ? s[metric] * 1000 : metric === 'success_rate' ? s[metric] * 100 : s[metric]
  );
  const maxVal = Math.max(...values, 1e-9);

  return (
    <div style={cardStyle}>
      <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', flexWrap: 'wrap', gap: 8, marginBottom: 10 }}>
        <div>
          <h3 style={{ margin: 0, fontSize: 14, color: '#0f172a' }}>Solver Benchmark Comparison</h3>
          {ipcMs !== undefined && (
            <span style={{ fontSize: 11, color: '#64748b' }}>
              Worker IPC roundtrip: {ipcMs.toFixed(2)} ms (excluded from solve times)
            </span>
          )}
        </div>
        <div style={{ display: 'flex', gap: 8, alignItems: 'center' }}>
          <label style={{ fontSize: 12, color: '#475569' }}>
            Trials:
            <input
              type="number"
              min={5}
              max={200}
              value={numTasks}
              onChange={(e) => setNumTasks(Math.max(5, Number(e.target.value)))}
              style={{ ...inputStyle, width: 58, marginLeft: 6 }}
            />
          </label>
          <button
            onClick={() => onRunBenchmark(numTasks)}
            disabled={isRunning}
            style={{ ...btnStyle, background: isRunning ? '#94a3b8' : '#2563eb' }}
          >
            {isRunning ? 'Running...' : 'Run Benchmark'}
          </button>
        </div>
      </div>

      {stats.length === 0 ? (
        <div style={{ color: '#64748b', fontSize: 12, padding: '8px 0' }}>
          Click &ldquo;Run Benchmark&rdquo; to evaluate all 8 C++ IK solvers on identical reachable Panda poses.
        </div>
      ) : (
        <>
          <div style={{ display: 'flex', gap: 5, flexWrap: 'wrap', marginBottom: 10 }}>
            {(Object.keys(METRIC_META) as MetricKey[]).map((k) => (
              <button
                key={k}
                onClick={() => setMetric(k)}
                style={{
                  padding: '4px 9px',
                  fontSize: 11,
                  fontWeight: 500,
                  borderRadius: 6,
                  border: metric === k ? '1px solid #93c5fd' : '1px solid #cbd5e1',
                  background: metric === k ? '#eff6ff' : '#f8fafc',
                  color: metric === k ? '#1d4ed8' : '#475569',
                  cursor: 'pointer',
                }}
              >
                {METRIC_META[k].label}
              </button>
            ))}
          </div>

          {/* Horizontal Bar Chart */}
          <div style={{ display: 'flex', flexDirection: 'column', gap: 6, marginBottom: 12 }}>
            {stats.map((s) => {
              const rawVal = s[metric];
              const scaled =
                metric === 'mean_pos_error' ? rawVal * 1000 : metric === 'success_rate' ? rawVal * 100 : rawVal;
              const pct = Math.min(100, Math.max(2, (scaled / maxVal) * 100));
              return (
                <div
                  key={s.solver_name}
                  style={{ display: 'grid', gridTemplateColumns: '135px 1fr 74px', alignItems: 'center', gap: 8 }}
                >
                  <span
                    style={{
                      fontSize: 11,
                      color: '#334155',
                      fontFamily: 'monospace',
                      overflow: 'hidden',
                      textOverflow: 'ellipsis',
                    }}
                  >
                    {s.solver_name}
                  </span>
                  <div style={{ background: '#e2e8f0', borderRadius: 4, height: 12, overflow: 'hidden' }}>
                    <div
                      style={{
                        width: `${pct}%`,
                        height: '100%',
                        background: meta.color,
                        borderRadius: 4,
                        transition: 'width 0.3s ease',
                      }}
                    />
                  </div>
                  <span style={{ fontSize: 11, color: '#0f172a', textAlign: 'right', fontFamily: 'monospace' }}>
                    {meta.format(rawVal)} {meta.unit}
                  </span>
                </div>
              );
            })}
          </div>

          {/* Full Metrics Table */}
          <div style={{ overflowX: 'auto' }}>
            <table style={{ width: '100%', borderCollapse: 'collapse', fontSize: 11, fontFamily: 'monospace' }}>
              <thead>
                <tr style={{ color: '#64748b', borderBottom: '1px solid #cbd5e1', textAlign: 'right' }}>
                  <th style={{ textAlign: 'left', padding: '5px 4px' }}>Solver</th>
                  <th style={{ padding: '5px 4px' }}>Succ%</th>
                  <th style={{ padding: '5px 4px' }}>Mean(ms)</th>
                  <th style={{ padding: '5px 4px' }}>Med(ms)</th>
                  <th style={{ padding: '5px 4px' }}>P95(ms)</th>
                  <th style={{ padding: '5px 4px' }}>Iters</th>
                  <th style={{ padding: '5px 4px' }}>Disp</th>
                  <th style={{ padding: '5px 4px' }}>Manip</th>
                  <th style={{ padding: '5px 4px' }}>Viol</th>
                </tr>
              </thead>
              <tbody>
                {stats.map((s) => (
                  <tr key={s.solver_name} style={{ borderBottom: '1px solid #f1f5f9', textAlign: 'right', color: '#0f172a' }}>
                    <td style={{ textAlign: 'left', padding: '5px 4px', color: '#2563eb', fontWeight: 600 }}>
                      {s.solver_name}
                    </td>
                    <td style={{ padding: '5px 4px' }}>{(s.success_rate * 100).toFixed(0)}%</td>
                    <td style={{ padding: '5px 4px' }}>{s.mean_time_ms.toFixed(3)}</td>
                    <td style={{ padding: '5px 4px' }}>{s.median_time_ms.toFixed(3)}</td>
                    <td style={{ padding: '5px 4px' }}>{s.p95_time_ms.toFixed(3)}</td>
                    <td style={{ padding: '5px 4px' }}>{s.mean_iterations.toFixed(1)}</td>
                    <td style={{ padding: '5px 4px' }}>{s.mean_joint_displacement.toFixed(2)}</td>
                    <td style={{ padding: '5px 4px' }}>{s.mean_manipulability.toFixed(4)}</td>
                    <td
                      style={{
                        padding: '5px 4px',
                        color: s.joint_limit_violations > 0 ? '#dc2626' : '#059669',
                        fontWeight: 600,
                      }}
                    >
                      {s.joint_limit_violations}
                    </td>
                  </tr>
                ))}
              </tbody>
            </table>
          </div>
        </>
      )}
    </div>
  );
};

const cardStyle: React.CSSProperties = {
  background: '#ffffff',
  border: '1px solid #e2e8f0',
  borderRadius: 10,
  padding: 14,
  boxShadow: '0 1px 3px rgba(15, 23, 42, 0.05)',
};

const inputStyle: React.CSSProperties = {
  background: '#f8fafc',
  border: '1px solid #cbd5e1',
  borderRadius: 6,
  color: '#0f172a',
  padding: '4px 8px',
  fontSize: 12,
};

const btnStyle: React.CSSProperties = {
  border: 'none',
  borderRadius: 6,
  color: '#fff',
  padding: '6px 12px',
  fontSize: 12,
  fontWeight: 600,
  cursor: 'pointer',
};
