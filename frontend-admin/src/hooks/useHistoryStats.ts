import { useState, useEffect, useCallback, useRef } from 'react'

/**
 * 单个历史数据点（与后端 /api/history 返回的 point 字段对齐）
 */
export interface HistoryPoint {
  timestamp: number
  qps: number
  connections: number
  active_connections: number
  queue_size: number
  busy_threads: number
  avg_response_ms: number
  success_rate: number
  total_requests: number
  bytes_received: number
  bytes_sent: number
}

/**
 * /api/history 接口返回结构
 */
export interface HistoryResponse {
  from: number
  to: number
  count: number
  backend: string
  retention_days: number
  interval_seconds: number
  points: HistoryPoint[]
}

export interface UseHistoryStatsParams {
  /** 起始 Unix 秒级时间戳 */
  from: number
  /** 结束 Unix 秒级时间戳 */
  to: number
  /** 自动刷新间隔（毫秒），<=0 表示不刷新 */
  refreshInterval?: number
  /** 最大返回点数，默认 500 */
  maxPoints?: number
}

export interface UseHistoryStatsResult {
  data: HistoryResponse | null
  loading: boolean
  error: string | null
  refresh: () => void
}

const EMPTY_RESPONSE = (from: number, to: number): HistoryResponse => ({
  from,
  to,
  count: 0,
  backend: '',
  retention_days: 0,
  interval_seconds: 0,
  points: [],
})

/**
 * 获取历史趋势数据
 *
 * 调用后端 /api/history?from=&to=&max_points= 接口，
 * 支持 AbortController 防抖并可选自动刷新。
 */
export function useHistoryStats(
  params: UseHistoryStatsParams
): UseHistoryStatsResult {
  const { from, to, refreshInterval = 0, maxPoints = 500 } = params

  const [data, setData] = useState<HistoryResponse | null>(null)
  const [loading, setLoading] = useState<boolean>(true)
  const [error, setError] = useState<string | null>(null)
  const abortRef = useRef<AbortController | null>(null)

  const fetchHistory = useCallback(async () => {
    if (!from || !to || from >= to) {
      setLoading(false)
      return
    }

    // 取消上一次未完成的请求
    if (abortRef.current) {
      abortRef.current.abort()
    }
    const controller = new AbortController()
    abortRef.current = controller

    try {
      const url = `/api/history?from=${from}&to=${to}&max_points=${maxPoints}`
      const resp = await fetch(url, { signal: controller.signal })
      if (!resp.ok) {
        throw new Error(`HTTP ${resp.status}`)
      }
      const json = (await resp.json()) as HistoryResponse
      // 确保 points 字段存在，避免渲染崩溃
      if (!Array.isArray(json.points)) {
        json.points = []
      }
      setData(json)
      setError(null)
    } catch (err) {
      if ((err as Error)?.name === 'AbortError') return
      const msg = err instanceof Error ? err.message : 'Failed to fetch history'
      setError(msg)
      // 失败时给出空结构，让 UI 进入"暂无数据"分支而非崩溃
      setData((prev) => prev ?? EMPTY_RESPONSE(from, to))
      // eslint-disable-next-line no-console
      console.error('[useHistoryStats] fetch failed:', err)
    } finally {
      setLoading(false)
    }
  }, [from, to, maxPoints])

  // 初次加载 / 参数变化时拉取
  useEffect(() => {
    setLoading(true)
    fetchHistory()
    return () => {
      abortRef.current?.abort()
    }
  }, [fetchHistory])

  // 周期刷新
  useEffect(() => {
    if (!refreshInterval || refreshInterval <= 0) return
    const id = setInterval(() => {
      fetchHistory()
    }, refreshInterval)
    return () => clearInterval(id)
  }, [fetchHistory, refreshInterval])

  return { data, loading, error, refresh: fetchHistory }
}

export default useHistoryStats
