import { useState, useEffect, useCallback } from 'react'
import { TimeRange } from '../components/TimeRangeSelector'

export interface HistoryStats {
  start_time: number
  end_time: number
  count: number
  timestamps: number[]
  qps: number[]
  connections: number[]
  queue_size: number[]
  avg_response_ms: number[]
  success_rate: number[]
}

export function useHistoryStats(
  timeRange: TimeRange,
  customStartTime?: number,
  customEndTime?: number,
  maxPoints: number = 200
) {
  const [data, setData] = useState<HistoryStats | null>(null)
  const [loading, setLoading] = useState(true)
  const [error, setError] = useState<string | null>(null)

  const getTimeRangeSeconds = useCallback(() => {
    switch (timeRange) {
      case '1h': return 3600
      case '6h': return 21600
      case '24h': return 86400
      case 'custom': return 0
      default: return 3600
    }
  }, [timeRange])

  const fetchHistory = useCallback(async () => {
    try {
      setLoading(true)
      setError(null)

      let startTime: number
      let endTime: number

      if (timeRange === 'custom' && customStartTime && customEndTime) {
        startTime = Math.floor(customStartTime)
        endTime = Math.floor(customEndTime)
      } else {
        const now = Math.floor(Date.now() / 1000)
        const rangeSeconds = getTimeRangeSeconds()
        startTime = now - rangeSeconds
        endTime = now
      }

      const params = new URLSearchParams({
        start: startTime.toString(),
        end: endTime.toString(),
        max_points: maxPoints.toString()
      })

      const response = await fetch(`/api/history?${params}`)

      if (!response.ok) {
        throw new Error(`HTTP error! status: ${response.status}`)
      }

      const historyData: HistoryStats = await response.json()
      setData(historyData)
    } catch (err) {
      const errorMessage = err instanceof Error ? err.message : 'Failed to fetch history'
      setError(errorMessage)
      console.error('Error fetching history stats:', err)
    } finally {
      setLoading(false)
    }
  }, [timeRange, customStartTime, customEndTime, maxPoints, getTimeRangeSeconds])

  const refresh = useCallback(() => {
    fetchHistory()
  }, [fetchHistory])

  useEffect(() => {
    fetchHistory()
  }, [fetchHistory])

  return { data, loading, error, refresh }
}

export function formatHistoryToChartData(history: HistoryStats | null) {
  if (!history || !history.timestamps || history.timestamps.length === 0) {
    return []
  }

  return history.timestamps.map((ts, index) => ({
    timestamp: ts,
    timeLabel: new Date(ts * 1000).toLocaleTimeString('zh-CN'),
    qps: history.qps[index] || 0,
    connections: history.connections[index] || 0,
    queueSize: history.queue_size[index] || 0,
    avgResponseMs: history.avg_response_ms[index] || 0,
    successRate: history.success_rate[index] || 0,
  }))
}
