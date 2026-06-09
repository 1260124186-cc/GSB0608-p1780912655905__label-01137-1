import { useState } from 'react'
import { Clock, RefreshCw, Calendar, ChevronDown, ChevronUp, Check } from 'lucide-react'
import { TIME_RANGES } from '../hooks/useHistoryData'

interface TimeRangeSelectorProps {
  selectedRange: string
  onRangeChange: (range: string) => void
  onCustomRange?: (start: number, end: number) => void
  onRefresh?: () => void
  loading?: boolean
}

export default function TimeRangeSelector({
  selectedRange,
  onRangeChange,
  onCustomRange,
  onRefresh,
  loading
}: TimeRangeSelectorProps) {
  const [showCustom, setShowCustom] = useState(false)
  const [startDate, setStartDate] = useState('')
  const [startTime, setStartTime] = useState('00:00')
  const [endDate, setEndDate] = useState('')
  const [endTime, setEndTime] = useState('23:59')

  const applyCustomRange = () => {
    if (!startDate || !endDate || !onCustomRange) return

    const start = new Date(`${startDate}T${startTime}`)
    const end = new Date(`${endDate}T${endTime}`)

    const startTs = Math.floor(start.getTime() / 1000)
    const endTs = Math.floor(end.getTime() / 1000)

    if (startTs < endTs) {
      onCustomRange(startTs, endTs)
      onRangeChange('custom')
      setShowCustom(false)
    }
  }

  const setPresetRange = (range: string) => {
    onRangeChange(range)
    setShowCustom(false)
  }

  const today = new Date()
  const maxDate = today.toISOString().split('T')[0]

  return (
    <div className="flex flex-col gap-2">
      <div className="flex items-center gap-3 flex-wrap">
        <div className="flex items-center gap-2 text-slate-400">
          <Clock className="w-4 h-4" />
          <span className="text-sm font-medium">时间范围:</span>
        </div>

        <div className="flex items-center gap-1 bg-[#0f172a] rounded-lg p-1">
          {TIME_RANGES.map((range) => (
            <button
              key={range.value}
              onClick={() => setPresetRange(range.value)}
              className={`px-3 py-1.5 text-xs font-medium rounded-md transition-all flex items-center gap-1 ${
                selectedRange === range.value
                  ? 'bg-primary-500 text-white shadow-lg shadow-primary-500/20'
                  : 'text-slate-400 hover:text-white hover:bg-[#1e293b]'
              }`}
            >
              {selectedRange === range.value && <Check className="w-3 h-3" />}
              {range.label}
            </button>
          ))}
          <button
            onClick={() => setShowCustom(!showCustom)}
            className={`px-3 py-1.5 text-xs font-medium rounded-md transition-all flex items-center gap-1 ${
              selectedRange === 'custom'
                ? 'bg-primary-500 text-white shadow-lg shadow-primary-500/20'
                : 'text-slate-400 hover:text-white hover:bg-[#1e293b]'
            }`}
          >
            <Calendar className="w-3 h-3" />
            自定义
            {showCustom ? <ChevronUp className="w-3 h-3" /> : <ChevronDown className="w-3 h-3" />}
          </button>
        </div>

        {onRefresh && (
          <button
            onClick={onRefresh}
            disabled={loading}
            className="p-2 bg-[#1e293b] border border-[#334155] rounded-lg hover:border-primary-500 transition-colors disabled:opacity-50"
            title="刷新数据"
          >
            <RefreshCw className={`w-4 h-4 text-slate-400 ${loading ? 'animate-spin' : ''}`} />
          </button>
        )}
      </div>

      {showCustom && (
        <div className="flex items-end gap-4 flex-wrap bg-[#1e293b] border border-[#334155] rounded-lg p-4 animate-in fade-in slide-in-from-top-2">
          <div className="flex flex-col gap-1.5">
            <label className="text-xs text-slate-400">开始时间</label>
            <div className="flex gap-2">
              <input
                type="date"
                value={startDate}
                max={maxDate}
                onChange={(e) => setStartDate(e.target.value)}
                className="px-3 py-1.5 bg-[#0f172a] border border-[#334155] rounded text-white text-sm focus:outline-none focus:border-primary-500"
              />
              <input
                type="time"
                value={startTime}
                onChange={(e) => setStartTime(e.target.value)}
                className="px-3 py-1.5 bg-[#0f172a] border border-[#334155] rounded text-white text-sm focus:outline-none focus:border-primary-500"
              />
            </div>
          </div>

          <div className="flex flex-col gap-1.5">
            <label className="text-xs text-slate-400">结束时间</label>
            <div className="flex gap-2">
              <input
                type="date"
                value={endDate}
                max={maxDate}
                onChange={(e) => setEndDate(e.target.value)}
                className="px-3 py-1.5 bg-[#0f172a] border border-[#334155] rounded text-white text-sm focus:outline-none focus:border-primary-500"
              />
              <input
                type="time"
                value={endTime}
                onChange={(e) => setEndTime(e.target.value)}
                className="px-3 py-1.5 bg-[#0f172a] border border-[#334155] rounded text-white text-sm focus:outline-none focus:border-primary-500"
              />
            </div>
          </div>

          <button
            onClick={applyCustomRange}
            disabled={!startDate || !endDate}
            className="px-4 py-1.5 bg-primary-500 hover:bg-primary-600 text-white text-sm font-medium rounded-lg transition-colors disabled:opacity-50 disabled:cursor-not-allowed h-[34px]"
          >
            应用
          </button>
        </div>
      )}
    </div>
  )
}
