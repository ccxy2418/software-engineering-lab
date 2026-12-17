// Single transport for all pages. No page handles bearer tokens or HTTP parsing.
export class ApiError extends Error {
  constructor(status, code, message) {
    super(message);
    this.status = status;
    this.code = code
  }
  get uncertain() { return this.status === 0 || this.status >= 500 }
}
const messages =
    {
      UNAUTHENTICATED : '登录已失效，请重新登录',
      LOGIN_FAILED : '账号或密码错误',
      FORBIDDEN : '当前账号无权执行此操作',
      PRICE_CHANGED : '价格已变化，请刷新购物车，确认新报价后重新提交',
      OUT_OF_STOCK : '菜品库存不足或已下架',
      INVALID_STATE : '订单状态已变化，请以刷新后的状态为准',
      ALREADY_CLAIMED : '任务已被领取，请选择其他任务',
      QUALIFICATION_INACTIVE : '配送资格尚未生效或已被停用',
      SELF_CLAIM : '不能领取自己发布的任务',
      CREDENTIAL_EXPIRED : '取餐资料已到期，请联系管理员处理',
      STORE_CLOSED : '店铺暂停营业',
      REISSUE_REVIEW_REQUIRED : '需要管理员核实新凭证，本版暂不支持重新发布',
      CREDENTIAL_DISCLOSED : '该取餐码已披露，不能再次使用',
      DUPLICATE_CREDENTIAL : '该柜点和取餐码存在关联任务，请联系管理员',
      DATABASE_BUSY : '服务繁忙，请重试同一次操作',
    }
export function errorText(error) {
  if (error?.code === 'NETWORK')
    return '连接中断，结果尚不确定。请点击重试以恢复同一次操作。'
    return messages[error?.code] ? `${messages[error.code]}（${error.message}）`
                                 : error?.message || '请求失败，请稍后重试'
}
export function createApi({storage, fetcher = fetch, onUnauthorized = () => {}}) {
  async function call(method, path, body, key) {
    let response
    try {
      response = await fetcher(`/api${path}`, {
        method,
        headers : {
          'Content-Type' : 'application/json',
          ...(storage.getItem('campus.token')
                  ? {Authorization : `Bearer ${storage.getItem('campus.token')}`}
                  : {}),
          ...(key ? {'Idempotency-Key' : key} : {}),
        },
        body : method === 'GET' ? undefined : JSON.stringify(body ?? {}),
        signal : AbortSignal.timeout(20000),
      })
    } catch {
      throw new ApiError(0, 'NETWORK', 'Network interrupted')
    }
    let payload
    try {
      payload = await response.json()
    } catch {
      throw new ApiError(0, 'NETWORK', 'Invalid response; operation result unknown')
    }
    if (!response.ok) {
      if (response.status === 401 && path !== '/auth/login')
        onUnauthorized()
        throw new ApiError(response.status, payload.error?.code || 'HTTP_ERROR',
                           payload.error?.message || `HTTP ${response.status}`)
    }
    return payload.data
  }
  return {
    get(path, query = {}) {
      const params = new URLSearchParams(
          Object.entries(query).filter(([, v ]) => v !== '' && v !== null && v !== undefined))
      return call('GET', path + (params.size ? `?${params}` : ''))
    }
    ,
        async post(path, body = {}) {
      // Store only a fingerprint and UUID. Never persist pickup codes, contact details or request bodies.
      const input = `${storage.getItem('campus.token') || ''}:${path}:${JSON.stringify(body)}`
      const digest = await crypto.subtle.digest('SHA-256', new TextEncoder().encode(input))
      const slot = 'campus.request.' +
                   Array.from(new Uint8Array(digest), b => b.toString(16).padStart(2, '0')).join('')
      const key = storage.getItem(slot) || crypto.randomUUID()
      storage.setItem(slot, key)
      try {
        const result = await call('POST', path, body, key)
        storage.removeItem(slot)
        return result
      } catch (error) {
        // Retain on transport/server failures: the transaction may already have committed.
        if (!error.uncertain)
          storage.removeItem(slot)
          throw error
      }
    }
    ,
  }
}
export const api = createApi({
  storage : sessionStorage,
  onUnauthorized : () => window.dispatchEvent(new Event('campus:expired'))
})
