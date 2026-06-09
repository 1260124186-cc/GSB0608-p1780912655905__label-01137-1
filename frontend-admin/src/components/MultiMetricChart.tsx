import { useMemo, useState } from 'react'
import {
  Line,
  XAxis,
  YAxis,
  CartesianGrid,
  Tooltip,
  ResponsiveContainer,
  Legend,
  Area,
  ComposedChart,
} from 'recharts'
import { LineChart as LineChartIcon, RefreshCw } from 'lucide-react'
import type { HistoryPoint } from '../hooks/useHistoryStats'

interface MultiMetricChartProps {
  points: HistoryPoint[]
  loading?: boolean
  onRefresh?: () => void
  backend?: string
  retentionDays?: number
  intervalSeconds?: number
}

interface MetricConfig {
  key: keyof HistoryPoint
  label: string
  color: string
  yAxisId: 'left' | 'right'
  /** 默认是否启用 */
  enabledByDefault: boolean
  /** 渲染样式 */
  type: 'line' | 'area'
}

const METRICS: MetricConfig[] = [
  { key: 'qps', label: 'QPS', color: '#22c55e', yAxisId: 'left', enabledByDefault: true, type: 'area' },
  { key: 'connections', label: '连接数', color: '#0ea5e9', yAxisId: 'right', enabledByDefault: true, type: 'line' },
  { key: 'queue_size', label: '队列长度', color: '#f59e0b', yAxisId: 'right', enabledByDefault: true, type: 'line' },
  { key: 'active_connections', label: '活跃连接', color: '#a855f7', yAxisId: 'right', enabledByDefault: false, type: 'line' },
  { key: 'busy_threads', label: '忙碌线程', color: '#ec4899', yAxisId: 'right', enabledByDefault: false, type: 'line' },
  { key: 'avg_response_ms', label: '平均响应(ms)', color: '#ef4444', yAxisId: 'left', enabledByDefault: false, type: 'line' },
]

const formatTime = (ts: number, span: number) => {
  const d = new Date(ts * 1000)
  const pad = (n: number) => String(n).padStart(2, '0')
  if (span > 24 * 3600) {
    return `${pad(d.getMonth() + 1)}/${pad(d.getDate())} ${pad(d.getHours())}:${pad(d.getMinutes())}`
  }
  return `${pad(d.getHours())}:${pad(d.getMinutes())}`
}

export default function MultiMetricChart({
  points,
  loading = false,
  onRefresh,
  backend,
  retentionDays,
  intervalSeconds,
}: MultiMetricChartProps) {
  const [enabledKeys, setEnabledKeys] = useState<Set<string>>(
    new Set(METRICS.filter((m) => m.enabledByDefault).map((m) => m.key as string))
  )

  const chartData = useMemo(() => {
    if (!points || points.length === 0) return []
    const span = points.length > 1 ? points[points.length - 1].timestamp - points[0].timestamp : 0
    return points.map((p) => ({
      ...p,
      _label: formatTime(p.timestamp, span),
    }))
  }, [points])

  const toggleMetric = (key: string) => {
    setEnabledKeys((prev) => {
      const next = new Set(prev)
      if (next.has(key)) next.delete(key)
      else next.add(key)
      return next
    })
  }

  const enabledMetrics = METRICS.filter((m) => enabledKeys.has(m.key as string))

  return (
    <div className="bg-[#1e293b] rounded-xl border border-[#334155] p-6">
      <div className="flex items-center justify-between mb-4">
        <div className="flex items-center gap-3">
          <div className="p-2 bg-primary-500/10 rounded-lg">
            <LineChartIcon className="w-5 h-5 text-primary-400" />
          </div>
          <div>
            <h3 className="text-lg font-semibold text-white">多指标趋势</h3>
            <p className="text-xs text-slate-500">
              历史数据持久化{backend ? ` · ${backend}` : ''}
              {intervalSeconds ? ` · 每${intervalSeconds}s采集` : ''}
              {retentionDays ? ` · 保留${retentionDays}天` : ''}
            </p>
          </div>
        </div>

        {onRefresh && (
          <button
            onClick={onRefresh}
            disabled={loading}
            className="p-2 bg-[#0f172a] border border-[#334155] rounded-lg hover:border-primary-500 transition-colors disabled:opacity-50"
            title="刷新"
          >
            <RefreshCw className={`w-4 h-4 text-slate-400 ${loading ? 'animate-spin' : ''}`} />
          </button>
        )}
      </div>

      {/* 指标开关 */}
      <div className="flex flex-wrap gap-2 mb-4">
        {METRICS.map((m) => {
          const active = enabledKeys.has(m.key as string)
          return (
            <button
              key={m.key as string}
              onClick={() => toggleMetric(m.key as string)}
              className={`px-3 py-1 text-xs font-medium rounded-full border transition-colors flex items-center gap-1.5 ${
                active
                  ? 'border-transparent text-white'
                  : 'border-[#334155] text-slate-500 bg-[#0f172a]'
              }`}
              style={active ? { backgroundColor: `${m.color}30`, borderColor: m.color, color: m.color } : undefined}
            >
              <span
                className="w-2 h-2 rounded-full"
                style={{ backgroundColor: active ? m.color : '#475569' }}
              />
              {m.label}
            </button>
          )
        })}
      </div>

      <div className="h-80">
        {chartData.length > 0 ? (
          <ResponsiveContainer width="100%" height="100%">
            <ComposedChart data={chartData} margin={{ top: 10, right: 20, left: 0, bottom: 0 }}>
              <defs>
                {METRICS.map((m) => (
                  <linearGradient key={m.key as string} id={`grad-${m.key as string}`} x1="0" y1="0" x2="0" y2="1">
                    <stop offset="5%" stopColor={m.color} stopOpacity={0.3} />
                    <stop offset="95%" stopColor={m.color} stopOpacity={0} />
                  </linearGradient>
                ))}
              </defs>
              <CartesianGrid strokeDasharray="3 3" stroke="#334155" />
              <XAxis
                dataKey="_label"
                stroke="#64748b"
                tick={{ fill: '#64748b', fontSize: 11 }}
                tickLine={{ stroke: '#334155' }}
                minTickGap={40}
              />
              <YAxis
                yAxisId="left"
                stroke="#22c55e"
                tick={{ fill: '#94a3b8', fontSize: 11 }}
                tickLine={{ stroke: '#334155' }}
              />
              <YAxis
                yAxisId="right"
                orientation="right"
                stroke="#0ea5e9"
                tick={{ fill: '#94a3b8', fontSize: 11 }}
                tickLine={{ stroke: '#334155' }}
              />
              <Tooltip
                contentStyle={{
                  backgroundColor: '#1e293b',
                  border: '1px solid #334155',
                  borderRadius: '8px',
                  color: '#f8fafc',
                }}
                labelStyle={{ color: '#94a3b8' }}
              />
              <Legend
                wrapperStyle={{ paddingTop: 8, fontSize: 12 }}
                iconType="circle"
              />
              {enabledMetrics.map((m) =>
                m.type === 'area' ? (
                  <Area
                    key={m.key as string}
                    type="monotone"
                    dataKey={m.key as string}
                    yAxisId={m.yAxisId}
                    name={m.label}
                    stroke={m.color}
                    strokeWidth={2}
                    fill={`url(#grad-${m.key as string})`}
                    dot={false}
                  />
                ) : (
                  <Line
                    key={m.key as string}
                    type="monotone"
                    dataKey={m.key as string}
                    yAxisId={m.yAxisId}
                    name={m.label}
                    stroke={m.color}
                    strokeWidth={2}
                    dot={false}
                  />
                )
              )}
            </ComposedChart>
          </ResponsiveContainer>
        ) : (
          <div className="flex items-center justify-center h-full text-slate-500 text-sm">
            {loading ? '加载中...' : '该时间范围内暂无历史数据'}
          </div>
        )}
      </div>

      {chartData.length > 0 && (
        <p className="text-xs text-slate-500 mt-2">
          共 {chartData.length} 个数据点 ·{' '}
          {new Date(chartData[0].timestamp * 1000).toLocaleString()} →{' '}
          {new Date(chartData[chartData.length - 1].timestamp * 1000).toLocaleString()}
        </p>
      )}
    </div>
  )
}
