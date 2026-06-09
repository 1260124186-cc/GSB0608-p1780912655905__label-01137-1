import { useState } from 'react'
import {
  ComposedChart,
  Line,
  Area,
  XAxis,
  YAxis,
  CartesianGrid,
  Tooltip,
  Legend,
  ResponsiveContainer,
} from 'recharts'
import { TrendingUp, Activity, Users, List, Eye, EyeOff } from 'lucide-react'
import { HistoryDataPoint, formatTimeShort, formatTimestamp } from '../hooks/useHistoryData'

interface TrendChartProps {
  data: HistoryDataPoint[]
  title?: string
}

interface MetricConfig {
  key: keyof HistoryDataPoint
  label: string
  color: string
  type: 'line' | 'area'
  yAxisId: string
  icon: React.ReactNode
}

const METRICS: MetricConfig[] = [
  {
    key: 'qps',
    label: 'QPS',
    color: '#22c55e',
    type: 'line',
    yAxisId: 'left',
    icon: <Activity className="w-4 h-4" />
  },
  {
    key: 'connections',
    label: '连接数',
    color: '#0ea5e9',
    type: 'area',
    yAxisId: 'left',
    icon: <Users className="w-4 h-4" />
  },
  {
    key: 'queue_size',
    label: '队列长度',
    color: '#f59e0b',
    type: 'line',
    yAxisId: 'right',
    icon: <List className="w-4 h-4" />
  },
]

export default function TrendChart({ data, title = '历史趋势分析' }: TrendChartProps) {
  const [visibleMetrics, setVisibleMetrics] = useState<Set<string>>(
    new Set(METRICS.map(m => m.key as string))
  )

  const toggleMetric = (key: string) => {
    setVisibleMetrics(prev => {
      const next = new Set(prev)
      if (next.has(key)) {
        next.delete(key)
      } else {
        next.add(key)
      }
      return next
    })
  }

  const chartData = data.map(point => ({
    ...point,
    timeLabel: formatTimeShort(point.timestamp),
    fullTime: formatTimestamp(point.timestamp),
  }))

  const CustomTooltip = ({ active, payload, label }: any) => {
    if (active && payload && payload.length) {
      const point = payload[0]?.payload
      return (
        <div className="bg-[#1e293b] border border-[#334155] rounded-lg p-3 shadow-xl">
          <p className="text-slate-400 text-xs mb-2">{point?.fullTime || label}</p>
          {payload.map((entry: any, index: number) => (
            <div key={index} className="flex items-center gap-2 text-sm">
              <span className="w-2 h-2 rounded-full" style={{ backgroundColor: entry.color }} />
              <span className="text-slate-300">{entry.name}:</span>
              <span className="text-white font-medium">
                {typeof entry.value === 'number' ? entry.value.toFixed(2) : entry.value}
              </span>
            </div>
          ))}
        </div>
      )
    }
    return null
  }

  return (
    <div className="bg-[#1e293b] rounded-xl border border-[#334155] p-6">
      <div className="flex items-center justify-between mb-6 flex-wrap gap-4">
        <div className="flex items-center gap-3">
          <div className="p-2 bg-purple-500/10 rounded-lg">
            <TrendingUp className="w-5 h-5 text-purple-400" />
          </div>
          <div>
            <h3 className="text-lg font-semibold text-white">{title}</h3>
            <p className="text-xs text-slate-500">Multi-Metric Overlay Chart</p>
          </div>
        </div>

        <div className="flex items-center gap-2 flex-wrap">
          {METRICS.map(metric => {
            const isVisible = visibleMetrics.has(metric.key as string)
            return (
              <button
                key={metric.key}
                onClick={() => toggleMetric(metric.key as string)}
                className={`flex items-center gap-1.5 px-3 py-1.5 text-xs font-medium rounded-lg transition-all border ${
                  isVisible
                    ? 'bg-[#0f172a] border-transparent'
                    : 'bg-transparent border-[#334155] opacity-50'
                }`}
                style={{ color: isVisible ? metric.color : '#64748b' }}
              >
                {isVisible ? <Eye className="w-3 h-3" /> : <EyeOff className="w-3 h-3" />}
                {metric.icon}
                <span>{metric.label}</span>
              </button>
            )
          })}
        </div>
      </div>

      <div className="h-80">
        {chartData.length > 0 ? (
          <ResponsiveContainer width="100%" height="100%">
            <ComposedChart data={chartData} margin={{ top: 10, right: 10, left: 0, bottom: 0 }}>
              <defs>
                <linearGradient id="connectionsGradient" x1="0" y1="0" x2="0" y2="1">
                  <stop offset="5%" stopColor="#0ea5e9" stopOpacity={0.3} />
                  <stop offset="95%" stopColor="#0ea5e9" stopOpacity={0} />
                </linearGradient>
              </defs>
              <CartesianGrid strokeDasharray="3 3" stroke="#334155" />
              <XAxis
                dataKey="timeLabel"
                stroke="#64748b"
                tick={{ fill: '#64748b', fontSize: 11 }}
                tickLine={{ stroke: '#334155' }}
                interval="preserveStartEnd"
              />
              <YAxis
                yAxisId="left"
                stroke="#64748b"
                tick={{ fill: '#64748b', fontSize: 11 }}
                tickLine={{ stroke: '#334155' }}
                label={{ value: 'QPS / 连接数', angle: -90, position: 'insideLeft', fill: '#64748b', fontSize: 11 }}
              />
              <YAxis
                yAxisId="right"
                orientation="right"
                stroke="#f59e0b"
                tick={{ fill: '#f59e0b', fontSize: 11 }}
                tickLine={{ stroke: '#334155' }}
                label={{ value: '队列长度', angle: 90, position: 'insideRight', fill: '#f59e0b', fontSize: 11 }}
              />
              <Tooltip content={<CustomTooltip />} />
              <Legend wrapperStyle={{ display: 'none' }} />

              {visibleMetrics.has('connections') && (
                <Area
                  type="monotone"
                  dataKey="connections"
                  name="连接数"
                  stroke="#0ea5e9"
                  strokeWidth={2}
                  fill="url(#connectionsGradient)"
                  yAxisId="left"
                />
              )}

              {visibleMetrics.has('qps') && (
                <Line
                  type="monotone"
                  dataKey="qps"
                  name="QPS"
                  stroke="#22c55e"
                  strokeWidth={2}
                  dot={false}
                  yAxisId="left"
                />
              )}

              {visibleMetrics.has('queue_size') && (
                <Line
                  type="monotone"
                  dataKey="queue_size"
                  name="队列长度"
                  stroke="#f59e0b"
                  strokeWidth={2}
                  strokeDasharray="5 5"
                  dot={false}
                  yAxisId="right"
                />
              )}
            </ComposedChart>
          </ResponsiveContainer>
        ) : (
          <div className="flex flex-col items-center justify-center h-full text-slate-500 gap-2">
            <TrendingUp className="w-12 h-12 opacity-30" />
            <p>暂无历史数据</p>
            <p className="text-xs">数据将在服务启动后每分钟采集一次</p>
          </div>
        )}
      </div>

      {data.length > 0 && (
        <div className="mt-4 pt-4 border-t border-[#334155] flex items-center justify-between text-xs text-slate-500">
          <span>数据点: {data.length}</span>
          <span>采样间隔: 1 分钟</span>
        </div>
      )}
    </div>
  )
}
