import { useState } from 'react'
import { LineChart, Line, XAxis, YAxis, CartesianGrid, Tooltip, ResponsiveContainer, Legend } from 'recharts'
import { Activity, Users, ListOrdered } from 'lucide-react'

export interface MetricDataPoint {
  timestamp: number
  timeLabel: string
  qps: number
  connections: number
  queueSize: number
}

interface MultiMetricChartProps {
  data: MetricDataPoint[]
  loading?: boolean
}

export default function MultiMetricChart({ data, loading }: MultiMetricChartProps) {
  const [visibleMetrics, setVisibleMetrics] = useState({
    qps: true,
    connections: true,
    queueSize: true,
  })

  const toggleMetric = (metric: keyof typeof visibleMetrics) => {
    setVisibleMetrics(prev => ({
      ...prev,
      [metric]: !prev[metric]
    }))
  }

  const metrics = [
    { key: 'qps' as const, label: 'QPS', color: '#22c55e', icon: Activity },
    { key: 'connections' as const, label: '连接数', color: '#0ea5e9', icon: Users },
    { key: 'queueSize' as const, label: '队列长度', color: '#f59e0b', icon: ListOrdered },
  ]

  const formatTime = (timestamp: number) => {
    const date = new Date(timestamp * 1000)
    return date.toLocaleTimeString('zh-CN', {
      hour: '2-digit',
      minute: '2-digit',
      second: '2-digit'
    })
  }

  const chartData = data.map(item => ({
    ...item,
    time: formatTime(item.timestamp),
  }))

  const CustomTooltip = ({ active, payload, label }: any) => {
    if (active && payload && payload.length) {
      return (
        <div className="bg-[#1e293b] border border-[#334155] rounded-lg p-3 shadow-lg">
          <p className="text-sm text-slate-400 mb-2">{label}</p>
          {payload.map((entry: any, index: number) => (
            <div key={index} className="flex items-center justify-between gap-4 text-sm">
              <div className="flex items-center gap-2">
                <div
                  className="w-3 h-3 rounded-full"
                  style={{ backgroundColor: entry.color }}
                />
                <span className="text-slate-300">{entry.name}</span>
              </div>
              <span className="text-white font-medium">{entry.value.toFixed(2)}</span>
            </div>
          ))}
        </div>
      )
    }
    return null
  }

  return (
    <div className="bg-[#1e293b] rounded-xl border border-[#334155] p-6">
      <div className="flex items-center justify-between mb-6">
        <div className="flex items-center gap-3">
          <div className="p-2 bg-purple-500/10 rounded-lg">
            <Activity className="w-5 h-5 text-purple-400" />
          </div>
          <div>
            <h3 className="text-lg font-semibold text-white">多指标趋势</h3>
            <p className="text-xs text-slate-500">QPS / 连接数 / 队列长度</p>
          </div>
        </div>

        <div className="flex gap-2">
          {metrics.map((metric) => {
            const Icon = metric.icon
            const isVisible = visibleMetrics[metric.key]
            return (
              <button
                key={metric.key}
                onClick={() => toggleMetric(metric.key)}
                className={`flex items-center gap-1.5 px-3 py-1.5 text-xs font-medium rounded-lg transition-colors ${
                  isVisible
                    ? 'bg-[#0f172a] text-white'
                    : 'bg-transparent text-slate-500 hover:text-slate-300'
                }`}
                style={{
                  borderLeft: isVisible ? `3px solid ${metric.color}` : '3px solid transparent'
                }}
              >
                <Icon className="w-3.5 h-3.5" style={{ color: isVisible ? metric.color : undefined }} />
                {metric.label}
              </button>
            )
          })}
        </div>
      </div>

      <div className="h-80">
        {loading ? (
          <div className="flex items-center justify-center h-full text-slate-500">
            加载中...
          </div>
        ) : chartData.length > 0 ? (
          <ResponsiveContainer width="100%" height="100%">
            <LineChart data={chartData} margin={{ top: 5, right: 30, left: 20, bottom: 5 }}>
              <CartesianGrid strokeDasharray="3 3" stroke="#334155" />
              <XAxis
                dataKey="time"
                stroke="#64748b"
                tick={{ fill: '#64748b', fontSize: 12 }}
                tickLine={{ stroke: '#334155' }}
                interval="preserveStartEnd"
              />
              <YAxis
                stroke="#64748b"
                tick={{ fill: '#64748b', fontSize: 12 }}
                tickLine={{ stroke: '#334155' }}
                yAxisId="left"
              />
              <YAxis
                yAxisId="right"
                orientation="right"
                stroke="#64748b"
                tick={{ fill: '#64748b', fontSize: 12 }}
                tickLine={{ stroke: '#334155' }}
              />
              <Tooltip content={<CustomTooltip />} />
              <Legend
                wrapperStyle={{ display: 'none' }}
              />

              {visibleMetrics.qps && (
                <Line
                  yAxisId="left"
                  type="monotone"
                  dataKey="qps"
                  name="QPS"
                  stroke="#22c55e"
                  strokeWidth={2}
                  dot={false}
                  activeDot={{ r: 4, fill: '#22c55e' }}
                />
              )}

              {visibleMetrics.connections && (
                <Line
                  yAxisId="left"
                  type="monotone"
                  dataKey="connections"
                  name="连接数"
                  stroke="#0ea5e9"
                  strokeWidth={2}
                  dot={false}
                  activeDot={{ r: 4, fill: '#0ea5e9' }}
                />
              )}

              {visibleMetrics.queueSize && (
                <Line
                  yAxisId="right"
                  type="monotone"
                  dataKey="queueSize"
                  name="队列长度"
                  stroke="#f59e0b"
                  strokeWidth={2}
                  dot={false}
                  activeDot={{ r: 4, fill: '#f59e0b' }}
                />
              )}
            </LineChart>
          </ResponsiveContainer>
        ) : (
          <div className="flex items-center justify-center h-full text-slate-500">
            暂无历史数据
          </div>
        )}
      </div>
    </div>
  )
}
