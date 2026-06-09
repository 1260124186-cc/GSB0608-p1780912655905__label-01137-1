import React, { useState, useMemo } from 'react'
import {
  ComposedChart,
  Line,
  XAxis,
  YAxis,
  CartesianGrid,
  Tooltip,
  Legend,
  ResponsiveContainer,
} from 'recharts'
import { Activity, Users, Layers, AlertTriangle } from 'lucide-react'
import type { HistoricalDataPoint } from '../hooks/useHistoricalStats'

interface MultiMetricChartProps {
  data: HistoricalDataPoint[]
  loading?: boolean
  error?: string | null
}

interface MetricToggle {
  key: string
  label: string
  color: string
  icon: React.ReactNode
  active: boolean
}

function formatTime(ts: string): string {
  try {
    const normalized = ts.replace('T', ' ').replace(/\.(\d{3})$/, '')
    const d = new Date(normalized)
    if (isNaN(d.getTime())) {
      if (ts.length >= 16) return ts.substring(11, 16)
      return ts
    }
    return `${d.getHours().toString().padStart(2, '0')}:${d.getMinutes().toString().padStart(2, '0')}`
  } catch {
    return ts.substring(11, 16)
  }
}

function formatFullTime(ts: string): string {
  try {
    const normalized = ts.replace('T', ' ').replace(/\.(\d{3})$/, '')
    const d = new Date(normalized)
    if (isNaN(d.getTime())) return ts
    return d.toLocaleString()
  } catch {
    return ts
  }
}

export default function MultiMetricChart({ data, loading, error }: MultiMetricChartProps) {
  const [metrics, setMetrics] = useState<MetricToggle[]>([
    { key: 'qps', label: 'QPS', color: '#22c55e', icon: <Activity className="w-3 h-3" />, active: true },
    { key: 'current_connections', label: '连接数', color: '#0ea5e9', icon: <Users className="w-3 h-3" />, active: true },
    { key: 'queue_size', label: '队列长度', color: '#f59e0b', icon: <Layers className="w-3 h-3" />, active: true },
  ])

  const toggleMetric = (key: string) => {
    setMetrics(prev => prev.map(m => m.key === key ? { ...m, active: !m.active } : m))
  }

  const chartData = useMemo(() => {
    if (!data || data.length === 0) return []
    return data.map(point => ({
      time: formatTime(point.timestamp),
      fullTime: formatFullTime(point.timestamp),
      qps: Number(point.qps) || 0,
      current_connections: Number(point.current_connections) || 0,
      queue_size: Number(point.queue_size) || 0,
    }))
  }, [data])

  const stats = useMemo(() => {
    if (chartData.length === 0) return null
    const avgQps = chartData.reduce((s, d) => s + d.qps, 0) / chartData.length
    const maxConn = Math.max(...chartData.map(d => d.current_connections))
    const maxQueue = Math.max(...chartData.map(d => d.queue_size))
    const maxQps = Math.max(...chartData.map(d => d.qps))
    return { avgQps, maxConn, maxQueue, maxQps }
  }, [chartData])

  const activeMetrics = metrics.filter(m => m.active)
  const hasLeftAxis = activeMetrics.some(m => m.key === 'qps')
  const hasRightAxis = activeMetrics.some(m => m.key !== 'qps')

  return (
    <div className="bg-[#1e293b] rounded-xl border border-[#334155] p-6">
      <div className="flex items-center justify-between mb-4">
        <div className="flex items-center gap-3">
          <div className="p-2 bg-violet-500/10 rounded-lg">
            <Activity className="w-5 h-5 text-violet-400" />
          </div>
          <div>
            <h3 className="text-lg font-semibold text-white">多指标趋势</h3>
            <p className="text-xs text-slate-500">QPS + 连接数 + 队列长度</p>
          </div>
        </div>

        <div className="flex items-center gap-1">
          {metrics.map(m => (
            <button
              key={m.key}
              onClick={() => toggleMetric(m.key)}
              className={`flex items-center gap-1 px-2 py-1 text-xs rounded transition-colors ${
                m.active ? 'text-white' : 'text-slate-500 opacity-50'
              }`}
              style={m.active ? { backgroundColor: m.color + '20', border: `1px solid ${m.color}60` } : { border: '1px solid transparent' }}
            >
              {m.icon}
              {m.label}
            </button>
          ))}
        </div>
      </div>

      <div className="h-72">
        {loading ? (
          <div className="flex items-center justify-center h-full text-slate-500">
            <div className="animate-spin rounded-full h-6 w-6 border-b-2 border-purple-400 mr-2" />
            加载中...
          </div>
        ) : error ? (
          <div className="flex flex-col items-center justify-center h-full text-slate-500 gap-2">
            <AlertTriangle className="w-8 h-8 text-red-400" />
            <span className="text-red-400 text-sm">{error}</span>
            <span className="text-xs text-slate-600">请确认后端服务已启动且持久化模块已开启</span>
          </div>
        ) : chartData.length > 0 ? (
          <ResponsiveContainer width="100%" height="100%">
            <ComposedChart data={chartData}>
              <defs>
                <linearGradient id="qpsMultiGrad" x1="0" y1="0" x2="0" y2="1">
                  <stop offset="5%" stopColor="#22c55e" stopOpacity={0.15} />
                  <stop offset="95%" stopColor="#22c55e" stopOpacity={0} />
                </linearGradient>
                <linearGradient id="connMultiGrad" x1="0" y1="0" x2="0" y2="1">
                  <stop offset="5%" stopColor="#0ea5e9" stopOpacity={0.15} />
                  <stop offset="95%" stopColor="#0ea5e9" stopOpacity={0} />
                </linearGradient>
                <linearGradient id="queueMultiGrad" x1="0" y1="0" x2="0" y2="1">
                  <stop offset="5%" stopColor="#f59e0b" stopOpacity={0.15} />
                  <stop offset="95%" stopColor="#f59e0b" stopOpacity={0} />
                </linearGradient>
              </defs>
              <CartesianGrid strokeDasharray="3 3" stroke="#334155" />
              <XAxis
                dataKey="time"
                stroke="#64748b"
                tick={{ fill: '#64748b', fontSize: 11 }}
                tickLine={{ stroke: '#334155' }}
                interval="preserveStartEnd"
              />
              {hasLeftAxis && (
                <YAxis
                  yAxisId="left"
                  stroke="#64748b"
                  tick={{ fill: '#64748b', fontSize: 11 }}
                  tickLine={{ stroke: '#334155' }}
                  label={{ value: 'QPS', angle: -90, position: 'insideLeft', fill: '#22c55e', fontSize: 11 }}
                />
              )}
              {hasRightAxis && (
                <YAxis
                  yAxisId="right"
                  orientation="right"
                  stroke="#64748b"
                  tick={{ fill: '#64748b', fontSize: 11 }}
                  tickLine={{ stroke: '#334155' }}
                  label={{ value: '数量', angle: 90, position: 'insideRight', fill: '#0ea5e9', fontSize: 11 }}
                />
              )}
              <Tooltip
                contentStyle={{
                  backgroundColor: '#1e293b',
                  border: '1px solid #334155',
                  borderRadius: '8px',
                  color: '#f8fafc',
                  fontSize: 12,
                }}
                labelStyle={{ color: '#94a3b8' }}
                labelFormatter={(label: string, payload: Array<{ payload?: { fullTime?: string } }>) => {
                  if (payload && payload.length > 0 && payload[0].payload?.fullTime) {
                    return payload[0].payload.fullTime
                  }
                  return label
                }}
                formatter={(value: number, name: string) => {
                  const labels: Record<string, string> = {
                    qps: 'QPS',
                    current_connections: '连接数',
                    queue_size: '队列长度',
                  }
                  return [typeof value === 'number' ? value.toFixed(1) : value, labels[name] || name]
                }}
              />
              <Legend
                wrapperStyle={{ fontSize: 12, color: '#94a3b8' }}
                formatter={(value: string) => {
                  const labels: Record<string, string> = {
                    qps: 'QPS',
                    current_connections: '连接数',
                    queue_size: '队列长度',
                  }
                  return labels[value] || value
                }}
              />
              {metrics.find(m => m.key === 'qps')?.active && (
                <Line
                  yAxisId="left"
                  type="monotone"
                  dataKey="qps"
                  stroke="#22c55e"
                  strokeWidth={2}
                  dot={false}
                  activeDot={{ r: 3 }}
                  connectNulls
                />
              )}
              {metrics.find(m => m.key === 'current_connections')?.active && (
                <Line
                  yAxisId="right"
                  type="monotone"
                  dataKey="current_connections"
                  stroke="#0ea5e9"
                  strokeWidth={2}
                  dot={false}
                  activeDot={{ r: 3 }}
                  connectNulls
                />
              )}
              {metrics.find(m => m.key === 'queue_size')?.active && (
                <Line
                  yAxisId="right"
                  type="monotone"
                  dataKey="queue_size"
                  stroke="#f59e0b"
                  strokeWidth={2}
                  dot={false}
                  activeDot={{ r: 3 }}
                  connectNulls
                />
              )}
            </ComposedChart>
          </ResponsiveContainer>
        ) : (
          <div className="flex flex-col items-center justify-center h-full text-slate-500 gap-2">
            <Activity className="w-8 h-8 text-slate-600" />
            <span>暂无历史数据</span>
            <span className="text-xs text-slate-600">请选择时间范围查询，或确认后端持久化模块已开启</span>
          </div>
        )}
      </div>

      {stats && chartData.length > 0 && (
        <div className="mt-3 pt-3 border-t border-[#334155] flex items-center gap-4 text-xs text-slate-400 flex-wrap">
          <span>数据点: {chartData.length}</span>
          <span>时间: {chartData[0]?.time} ~ {chartData[chartData.length - 1]?.time}</span>
          <span>平均 QPS: {stats.avgQps.toFixed(1)}</span>
          <span>峰值 QPS: {stats.maxQps.toFixed(1)}</span>
          <span>峰值连接: {stats.maxConn}</span>
          <span>峰值队列: {stats.maxQueue}</span>
        </div>
      )}
    </div>
  )
}
