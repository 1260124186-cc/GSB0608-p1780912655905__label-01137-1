import { useState, useEffect, useCallback, useRef } from 'react'

export interface HistoricalDataPoint {
  timestamp: string
  qps: number
  avg_response_ms: number
  success_rate: number
  current_connections: number
  active_connections: number
  total_connections: number
  busy_threads: number
  queue_size: number
  total_blocks: number
  allocated_blocks: number
  free_blocks: number
  total_requests: number
  success_requests: number
  failed_requests: number
}

export interface HistoricalData {
  start: string
  end: string
  count: number
  snapshots: HistoricalDataPoint[]
}

export interface PersistenceConfig {
  backend: string
  retention_days: number
  snapshot_interval_seconds: number
  sqlite_path: string
  csv_path: string
  influxdb_url: string
  influxdb_org: string
  influxdb_bucket: string
  running: boolean
}

export interface TimeRange {
  start: string
  end: string
  label: string
}

function toISO(date: Date): string {
  const pad = (n: number) => n.toString().padStart(2, '0')
  return `${date.getFullYear()}-${pad(date.getMonth() + 1)}-${pad(date.getDate())}T${pad(date.getHours())}:${pad(date.getMinutes())}:${pad(date.getSeconds())}.000`
}

export function getPresetRange(preset: string): TimeRange {
  const now = new Date()
  const end = toISO(now)
  let start: string

  switch (preset) {
    case '1h':
      start = toISO(new Date(now.getTime() - 60 * 60 * 1000))
      return { start, end, label: '最近 1 小时' }
    case '6h':
      start = toISO(new Date(now.getTime() - 6 * 60 * 60 * 1000))
      return { start, end, label: '最近 6 小时' }
    case '24h':
      start = toISO(new Date(now.getTime() - 24 * 60 * 60 * 1000))
      return { start, end, label: '最近 24 小时' }
    case '7d':
      start = toISO(new Date(now.getTime() - 7 * 24 * 60 * 60 * 1000))
      return { start, end, label: '最近 7 天' }
    default:
      start = toISO(new Date(now.getTime() - 60 * 60 * 1000))
      return { start, end, label: '最近 1 小时' }
  }
}

export function useHistoricalStats(timeRange: TimeRange | null, autoRefreshMs: number = 0) {
  const [data, setData] = useState<HistoricalData | null>(null)
  const [loading, setLoading] = useState(false)
  const [error, setError] = useState<string | null>(null)
  const refreshKeyRef = useRef(0)

  const rangeKey = timeRange ? `${timeRange.start}|${timeRange.end}` : ''

  const fetchData = useCallback(async (start: string, end: string) => {
    setLoading(true)
    setError(null)

    try {
      const params = new URLSearchParams({ start, end })
      const response = await fetch(`/api/history?${params}`)

      if (!response.ok) {
        throw new Error(`HTTP error! status: ${response.status}`)
      }

      const result: HistoricalData = await response.json()
      setData(result)
    } catch (err) {
      const errorMessage = err instanceof Error ? err.message : 'Failed to fetch historical data'
      setError(errorMessage)
      console.error('Error fetching historical data:', err)
    } finally {
      setLoading(false)
    }
  }, [])

  useEffect(() => {
    if (!timeRange) return

    fetchData(timeRange.start, timeRange.end)
  }, [rangeKey, fetchData])

  useEffect(() => {
    if (!autoRefreshMs || !timeRange) return

    const intervalId = setInterval(() => {
      fetchData(timeRange.start, timeRange.end)
    }, autoRefreshMs)

    return () => clearInterval(intervalId)
  }, [rangeKey, autoRefreshMs, fetchData, timeRange])

  const refetch = useCallback(() => {
    if (!timeRange) return
    refreshKeyRef.current += 1
    fetchData(timeRange.start, timeRange.end)
  }, [fetchData, timeRange])

  return { data, loading, error, refetch }
}

export async function fetchPersistenceConfig(): Promise<PersistenceConfig> {
  const response = await fetch('/api/persistence/config')
  if (!response.ok) throw new Error(`HTTP error! status: ${response.status}`)
  return response.json()
}

export async function updatePersistenceConfig(config: Partial<PersistenceConfig>): Promise<boolean> {
  const response = await fetch('/api/persistence/config', {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify(config),
  })
  if (!response.ok) return false
  const result = await response.json()
  return result.success === true
}
