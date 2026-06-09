import { useState } from 'react'
import { Clock, Calendar } from 'lucide-react'

export type TimeRange = '1h' | '6h' | '24h' | 'custom'

interface TimeRangeSelectorProps {
  value: TimeRange
  onChange: (range: TimeRange, startTime?: number, endTime?: number) => void
}

export default function TimeRangeSelector({
  value,
  onChange
}: TimeRangeSelectorProps) {
  const [showCustom, setShowCustom] = useState(false)
  const [tempStart, setTempStart] = useState('')
  const [tempEnd, setTempEnd] = useState('')

  const ranges: { value: TimeRange; label: string }[] = [
    { value: '1h', label: '最近 1 小时' },
    { value: '6h', label: '最近 6 小时' },
    { value: '24h', label: '最近 24 小时' },
    { value: 'custom', label: '自定义' },
  ]

  const handleRangeClick = (range: TimeRange) => {
    if (range === 'custom') {
      setShowCustom(true)
      const now = Date.now() / 1000
      setTempStart(new Date((now - 3600) * 1000).toISOString().slice(0, 16))
      setTempEnd(new Date(now * 1000).toISOString().slice(0, 16))
    } else {
      setShowCustom(false)
      onChange(range)
    }
  }

  const handleApplyCustom = () => {
    if (tempStart && tempEnd) {
      const startTime = new Date(tempStart).getTime() / 1000
      const endTime = new Date(tempEnd).getTime() / 1000
      onChange('custom', startTime, endTime)
    }
  }

  return (
    <div className="bg-[#1e293b] rounded-xl border border-[#334155] p-4">
      <div className="flex items-center gap-3 mb-4">
        <div className="p-2 bg-primary-500/10 rounded-lg">
          <Clock className="w-5 h-5 text-primary-400" />
        </div>
        <div>
          <h3 className="text-sm font-semibold text-white">时间范围</h3>
          <p className="text-xs text-slate-500">选择历史数据时间范围</p>
        </div>
      </div>

      <div className="grid grid-cols-4 gap-2 mb-3">
        {ranges.map((range) => (
          <button
            key={range.value}
            onClick={() => handleRangeClick(range.value)}
            className={`px-3 py-2 text-xs font-medium rounded-lg transition-colors ${
              value === range.value
                ? 'bg-primary-500 text-white'
                : 'bg-[#0f172a] text-slate-400 hover:text-white hover:bg-[#334155]'
            }`}
          >
            {range.value === '1h' ? '1小时' :
             range.value === '6h' ? '6小时' :
             range.value === '24h' ? '24小时' :
             <span className="flex items-center justify-center gap-1">
               <Calendar className="w-3 h-3" />
               自定义
             </span>}
          </button>
        ))}
      </div>

      {showCustom && (
        <div className="pt-3 border-t border-[#334155] space-y-3">
          <div className="grid grid-cols-2 gap-3">
            <div>
              <label className="block text-xs text-slate-400 mb-1">开始时间</label>
              <input
                type="datetime-local"
                value={tempStart}
                onChange={(e) => setTempStart(e.target.value)}
                className="w-full px-3 py-2 bg-[#0f172a] border border-[#334155] rounded-lg text-white text-sm focus:outline-none focus:border-primary-500"
              />
            </div>
            <div>
              <label className="block text-xs text-slate-400 mb-1">结束时间</label>
              <input
                type="datetime-local"
                value={tempEnd}
                onChange={(e) => setTempEnd(e.target.value)}
                className="w-full px-3 py-2 bg-[#0f172a] border border-[#334155] rounded-lg text-white text-sm focus:outline-none focus:border-primary-500"
              />
            </div>
          </div>
          <button
            onClick={handleApplyCustom}
            className="w-full px-4 py-2 bg-primary-500 text-white text-sm font-medium rounded-lg hover:bg-primary-600 transition-colors"
          >
            应用
          </button>
        </div>
      )}
    </div>
  )
}
