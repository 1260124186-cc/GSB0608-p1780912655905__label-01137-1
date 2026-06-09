import { Database, HardDrive, Clock, BarChart3 } from 'lucide-react'
import { HistoryDataPoint, HistoryConfig } from '../hooks/useHistoryData'

interface HistorySummaryProps {
  data: HistoryDataPoint[]
  config: HistoryConfig | null
}

export default function HistorySummary({ data, config }: HistorySummaryProps) {
  const stats = data.length > 0 ? {
    avgQps: data.reduce((sum, p) => sum + p.qps, 0) / data.length,
    maxQps: Math.max(...data.map(p => p.qps)),
    avgConnections: data.reduce((sum, p) => sum + p.connections, 0) / data.length,
    maxConnections: Math.max(...data.map(p => p.connections)),
    maxQueue: Math.max(...data.map(p => p.queue_size)),
    avgResponse: data.reduce((sum, p) => sum + p.avg_response_ms, 0) / data.length,
  } : null

  const formatDuration = (seconds: number): string => {
    if (seconds < 60) return `${seconds}秒`
    if (seconds < 3600) return `${Math.floor(seconds / 60)}分钟`
    const hours = Math.floor(seconds / 3600)
    const days = Math.floor(hours / 24)
    if (days > 0) return `${days}天${hours % 24}小时`
    return `${hours}小时`
  }

  return (
    <div className="bg-[#1e293b] rounded-xl border border-[#334155] p-6">
      <div className="flex items-center gap-3 mb-6">
        <div className="p-2 bg-blue-500/10 rounded-lg">
          <Database className="w-5 h-5 text-blue-400" />
        </div>
        <div>
          <h3 className="text-lg font-semibold text-white">历史数据统计</h3>
          <p className="text-xs text-slate-500">History Statistics</p>
        </div>
      </div>

      <div className="grid grid-cols-2 gap-4">
        <div className="bg-[#0f172a] rounded-lg p-4">
          <div className="flex items-center gap-2 mb-2">
            <BarChart3 className="w-4 h-4 text-green-400" />
            <span className="text-xs text-slate-400">QPS 统计</span>
          </div>
          <div className="space-y-1">
            <div className="flex justify-between">
              <span className="text-xs text-slate-500">平均</span>
              <span className="text-sm text-green-400 font-medium">
                {stats ? stats.avgQps.toFixed(1) : '-'}
              </span>
            </div>
            <div className="flex justify-between">
              <span className="text-xs text-slate-500">峰值</span>
              <span className="text-sm text-green-300 font-medium">
                {stats ? stats.maxQps.toFixed(1) : '-'}
              </span>
            </div>
          </div>
        </div>

        <div className="bg-[#0f172a] rounded-lg p-4">
          <div className="flex items-center gap-2 mb-2">
            <BarChart3 className="w-4 h-4 text-sky-400" />
            <span className="text-xs text-slate-400">连接数统计</span>
          </div>
          <div className="space-y-1">
            <div className="flex justify-between">
              <span className="text-xs text-slate-500">平均</span>
              <span className="text-sm text-sky-400 font-medium">
                {stats ? Math.round(stats.avgConnections) : '-'}
              </span>
            </div>
            <div className="flex justify-between">
              <span className="text-xs text-slate-500">峰值</span>
              <span className="text-sm text-sky-300 font-medium">
                {stats ? stats.maxConnections : '-'}
              </span>
            </div>
          </div>
        </div>

        <div className="bg-[#0f172a] rounded-lg p-4">
          <div className="flex items-center gap-2 mb-2">
            <Clock className="w-4 h-4 text-amber-400" />
            <span className="text-xs text-slate-400">响应时间</span>
          </div>
          <div className="flex justify-between">
            <span className="text-xs text-slate-500">平均响应</span>
            <span className="text-sm text-amber-400 font-medium">
              {stats ? `${stats.avgResponse.toFixed(2)} ms` : '-'}
            </span>
          </div>
        </div>

        <div className="bg-[#0f172a] rounded-lg p-4">
          <div className="flex items-center gap-2 mb-2">
            <HardDrive className="w-4 h-4 text-purple-400" />
            <span className="text-xs text-slate-400">存储配置</span>
          </div>
          <div className="space-y-1">
            <div className="flex justify-between">
              <span className="text-xs text-slate-500">后端</span>
              <span className="text-xs text-purple-400 font-medium uppercase">
                {config?.backend || '-'}
              </span>
            </div>
            <div className="flex justify-between">
              <span className="text-xs text-slate-500">保留期</span>
              <span className="text-xs text-purple-300 font-medium">
                {config ? formatDuration(config.retention_days * 86400) : '-'}
              </span>
            </div>
          </div>
        </div>
      </div>

      <div className="mt-4 pt-4 border-t border-[#334155] flex items-center justify-between text-xs">
        <span className="text-slate-500">总数据点</span>
        <span className="text-white font-medium">{data.length}</span>
      </div>
    </div>
  )
}
