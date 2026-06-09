import { useState, useEffect } from 'react'
import { Calendar, Clock } from 'lucide-react'

export type TimeRangePreset = '1h' | '6h' | '24h' | 'custom'

export interface TimeRange {
  preset: TimeRangePreset
  /** Unix 秒级时间戳 */
  from: number
  /** Unix 秒级时间戳 */
  to: number
}

interface TimeRangeSelectorProps {
  value: TimeRange
  onChange: (range: TimeRange) => void
}

const PRESETS: { key: TimeRangePreset; label: string; seconds: number }[] = [
  { key: '1h', label: '最近 1h', seconds: 3600 },
  { key: '6h', label: '最近 6h', seconds: 6 * 3600 },
  { key: '24h', label: '最近 24h', seconds: 24 * 3600 },
]

const toLocalInput = (ts: number): string => {
  if (!ts) return ''
  const d = new Date(ts * 1000)
  const pad = (n: number) => String(n).padStart(2, '0')
  return `${d.getFullYear()}-${pad(d.getMonth() + 1)}-${pad(d.getDate())}T${pad(d.getHours())}:${pad(d.getMinutes())}`
}

const fromLocalInput = (s: string): number => {
  if (!s) return 0
  return Math.floor(new Date(s).getTime() / 1000)
}

export default function TimeRangeSelector({ value, onChange }: TimeRangeSelectorProps) {
  const [customFrom, setCustomFrom] = useState<string>(toLocalInput(value.from))
  const [customTo, setCustomTo] = useState<string>(toLocalInput(value.to))

  useEffect(() => {
    if (value.preset !== 'custom') {
      setCustomFrom(toLocalInput(value.from))
      setCustomTo(toLocalInput(value.to))
    }
  }, [value])

  const applyPreset = (preset: TimeRangePreset, seconds: number) => {
    const now = Math.floor(Date.now() / 1000)
    onChange({ preset, from: now - seconds, to: now })
  }

  const applyCustom = () => {
    const from = fromLocalInput(customFrom)
    const to = fromLocalInput(customTo)
    if (!from || !to || from >= to) return
    onChange({ preset: 'custom', from, to })
  }

  return (
    <div className="bg-[#1e293b] rounded-xl border border-[#334155] p-4">
      <div className="flex items-center gap-3 mb-3">
        <div className="p-2 bg-primary-500/10 rounded-lg">
          <Clock className="w-4 h-4 text-primary-400" />
        </div>
        <h3 className="text-sm font-semibold text-white">时间范围</h3>
      </div>

      <div className="flex flex-wrap items-center gap-2">
        {PRESETS.map((p) => (
          <button
            key={p.key}
            onClick={() => applyPreset(p.key, p.seconds)}
            className={`px-3 py-1.5 text-xs font-medium rounded-lg border transition-colors ${
              value.preset === p.key
                ? 'bg-primary-500/20 border-primary-500 text-primary-300'
                : 'bg-[#0f172a] border-[#334155] text-slate-400 hover:text-white'
            }`}
          >
            {p.label}
          </button>
        ))}

        <button
          onClick={() => onChange({ ...value, preset: 'custom' })}
          className={`px-3 py-1.5 text-xs font-medium rounded-lg border transition-colors flex items-center gap-1 ${
            value.preset === 'custom'
              ? 'bg-primary-500/20 border-primary-500 text-primary-300'
              : 'bg-[#0f172a] border-[#334155] text-slate-400 hover:text-white'
          }`}
        >
          <Calendar className="w-3 h-3" /> 自定义
        </button>

        {value.preset === 'custom' && (
          <div className="flex items-center gap-2 ml-2">
            <input
              type="datetime-local"
              value={customFrom}
              onChange={(e) => setCustomFrom(e.target.value)}
              className="px-2 py-1 text-xs bg-[#0f172a] border border-[#334155] rounded text-slate-300 focus:outline-none focus:border-primary-500"
            />
            <span className="text-slate-500 text-xs">→</span>
            <input
              type="datetime-local"
              value={customTo}
              onChange={(e) => setCustomTo(e.target.value)}
              className="px-2 py-1 text-xs bg-[#0f172a] border border-[#334155] rounded text-slate-300 focus:outline-none focus:border-primary-500"
            />
            <button
              onClick={applyCustom}
              className="px-3 py-1 text-xs font-medium bg-primary-500/20 border border-primary-500 text-primary-300 rounded hover:bg-primary-500/30 transition-colors"
            >
              应用
            </button>
          </div>
        )}
      </div>
    </div>
  )
}
