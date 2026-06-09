import { useState, useEffect, useCallback } from 'react'

export interface HistoryDataPoint {
  timestamp: number
  qps: number
  connections: number
  queue_size: number
  active_threads: number
  avg_response_ms: number
  success_rate: number
  total_requests: number
  memory_used: number
}

export interface HistoryConfig {
  enabled: boolean
  backend: string
  retention_days: number
  snapshot_interval_seconds: number
}

export interface TimeRange {
  label: string
  value: string
  durationSeconds: number
}

export const TIME_RANGES: TimeRange[] = [
  { label: '最近 1小时', value: '1h', durationSeconds: 3600 },
  { label: '最近 6小时', value: '6h', durationSeconds: 6 * 3600 },
  { label: '最近 24小时', value: '24h', durationSeconds: 24 * 3600 },
  { label: '最近 7天', value: '7d', durationSeconds: 7 * 24 * 3600 },
]

export interface HistoryQueryResult {
  start_time: number
  end_time: number
  point_count: number
  points: HistoryDataPoint[]
}

export interface CustomRange {
  start: number
  end: number
}

export function useHistoryData(
  timeRange: string,
  autoRefresh: boolean = false,
  customRange?: CustomRange | null
) {
  const [data, setData] = useState<HistoryDataPoint[]>([])
  const [config, setConfig] = useState<HistoryConfig | null>(null)
  const [loading, setLoading] = useState(true)
  const [error, setError] = useState<string | null>(null)

  const fetchHistoryData = useCallback(async () => {
    try {
      let url = '/api/history'
      if (customRange) {
        url += `?start=${customRange.start}&end=${customRange.end}`
      } else {
        url += `?range=${timeRange}`
      }

      const response = await fetch(url)

      if (!response.ok) {
        throw new Error(`HTTP error! status: ${response.status}`)
      }

      const result: HistoryQueryResult = await response.json()
      setData(result.points || [])
      setError(null)
    } catch (err) {
      const errorMessage = err instanceof Error ? err.message : 'Failed to fetch history'
      setError(errorMessage)
      console.error('Error fetching history data:', err)
    } finally {
      setLoading(false)
    }
  }, [timeRange, customRange])

  const fetchConfig = useCallback(async () => {
    try {
      const response = await fetch('/api/history/config')
      if (response.ok) {
        const cfg: HistoryConfig = await response.json()
        setConfig(cfg)
      }
    } catch (err) {
      console.error('Error fetching history config:', err)
    }
  }, [])

  const refresh = useCallback(() => {
    setLoading(true)
    fetchHistoryData()
  }, [fetchHistoryData])

  useEffect(() => {
    fetchHistoryData()
    fetchConfig()
  }, [fetchHistoryData, fetchConfig])

  useEffect(() => {
    if (!autoRefresh) return

    const intervalId = setInterval(fetchHistoryData, 60000)
    return () => clearInterval(intervalId)
  }, [autoRefresh, fetchHistoryData])

  return { data, config, loading, error, refresh }
}

export function formatTimestamp(ts: number): string {
  const date = new Date(ts * 1000)
  return date.toLocaleTimeString('zh-CN', {
    hour: '2-digit',
    minute: '2-digit',
    month: '2-digit',
    day: '2-digit'
  })
}

export function formatTimeShort(ts: number): string {
  const date = new Date(ts * 1000)
  return date.toLocaleTimeString('zh-CN', {
    hour: '2-digit',
    minute: '2-digit'
  })
}
