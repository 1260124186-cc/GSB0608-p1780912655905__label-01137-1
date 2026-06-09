import { useState } from 'react'
import { Clock, Calendar, RefreshCw } from 'lucide-react'
import { TimeRange, getPresetRange } from '../hooks/useHistoricalStats'

interface TimeRangeSelectorProps {
  value: TimeRange | null
  onChange: (range: TimeRange) => void
  onRefresh?: () => void
  loading?: boolean
}

const presets = [
  { key: '1h', label: '1h' },
  { key: '6h', label: '6h' },
  { key: '24h', label: '24h' },
  { key: '7d', label: '7天' },
]

function fromDatetimeLocal(dt: string): string {
  return dt.replace(' ', 'T') + ':00.000'
}

export default function TimeRangeSelector({ value, onChange, onRefresh, loading }: TimeRangeSelectorProps) {
  const [showCustom, setShowCustom] = useState(false)
  const [customStart, setCustomStart] = useState('')
  const [customEnd, setCustomEnd] = useState('')

  const activePreset = presets.find(p => {
    if (!value) return false
    const range = getPresetRange(p.key)
    return value.start === range.start && value.end === range.end
  })

  const isCustom = value && !activePreset

  const handlePreset = (key: string) => {
    setShowCustom(false)
    onChange(getPresetRange(key))
  }

  const handleCustomApply = () => {
    if (customStart && customEnd) {
      setShowCustom(false)
      onChange({
        start: fromDatetimeLocal(customStart),
        end: fromDatetimeLocal(customEnd),
        label: `${customStart} ~ ${customEnd}`,
      })
    }
  }

  return (
    <div className="bg-[#1e293b] rounded-xl border border-[#334155] p-4">
      <div className="flex items-center gap-3 mb-3">
        <div className="p-2 bg-purple-500/10 rounded-lg">
          <Clock className="w-4 h-4 text-purple-400" />
        </div>
        <h3 className="text-sm font-semibold text-white">时间范围</h3>
        {value && (
          <span className="text-xs text-slate-400 ml-auto">{value.label}</span>
        )}
      </div>

      <div className="flex items-center gap-2 flex-wrap">
        {presets.map(p => (
          <button
            key={p.key}
            onClick={() => handlePreset(p.key)}
            className={`px-3 py-1.5 text-xs font-medium rounded-lg transition-colors ${
              activePreset?.key === p.key
                ? 'bg-purple-500/20 text-purple-300 border border-purple-500/40'
                : 'bg-[#0f172a] text-slate-400 border border-transparent hover:text-white hover:border-[#475569]'
            }`}
          >
            {p.label}
          </button>
        ))}

        <button
          onClick={() => setShowCustom(!showCustom)}
          className={`px-3 py-1.5 text-xs font-medium rounded-lg transition-colors flex items-center gap-1 ${
            isCustom || showCustom
              ? 'bg-purple-500/20 text-purple-300 border border-purple-500/40'
              : 'bg-[#0f172a] text-slate-400 border border-transparent hover:text-white hover:border-[#475569]'
          }`}
        >
          <Calendar className="w-3 h-3" />
          自定义
        </button>

        {onRefresh && (
          <button
            onClick={onRefresh}
            disabled={loading}
            className="px-2 py-1.5 text-xs font-medium rounded-lg bg-[#0f172a] text-slate-400 border border-transparent hover:text-white hover:border-[#475569] transition-colors disabled:opacity-50 ml-auto"
            title="刷新数据"
          >
            <RefreshCw className={`w-3.5 h-3.5 ${loading ? 'animate-spin' : ''}`} />
          </button>
        )}
      </div>

      {showCustom && (
        <div className="mt-3 pt-3 border-t border-[#334155] space-y-2">
          <div className="flex items-center gap-2">
            <label className="text-xs text-slate-400 w-8 shrink-0">起始</label>
            <input
              type="datetime-local"
              value={customStart}
              onChange={e => setCustomStart(e.target.value)}
              className="flex-1 px-2 py-1.5 bg-[#0f172a] border border-[#334155] rounded text-white text-xs focus:outline-none focus:border-purple-500"
            />
          </div>
          <div className="flex items-center gap-2">
            <label className="text-xs text-slate-400 w-8 shrink-0">结束</label>
            <input
              type="datetime-local"
              value={customEnd}
              onChange={e => setCustomEnd(e.target.value)}
              className="flex-1 px-2 py-1.5 bg-[#0f172a] border border-[#334155] rounded text-white text-xs focus:outline-none focus:border-purple-500"
            />
          </div>
          <button
            onClick={handleCustomApply}
            disabled={!customStart || !customEnd}
            className="w-full px-3 py-1.5 text-xs font-medium bg-purple-500/20 text-purple-300 rounded-lg hover:bg-purple-500/30 transition-colors disabled:opacity-40 disabled:cursor-not-allowed"
          >
            应用
          </button>
        </div>
      )}
    </div>
  )
}
