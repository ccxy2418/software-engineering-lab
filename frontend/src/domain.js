export const states = {
  pending_payment : '待支付',
  pending_accept : '待商家接单',
  preparing : '制作中',
  ready : '待取餐',
  waiting_claim : '待领取',
  claimed : '已领取',
  delivering : '配送中',
  delivered : '已送达',
  completed : '已完成',
  cancelled : '已取消',
  exception : '配送异常'
}
export const qualifications = {
  none : '未申请',
  pending : '待审核',
  active : '已开通',
  rejected : '未通过',
  disabled : '已停用'
}
export const refunds = {
  refunded : '已退款',
  failed : '退款失败',
  processing : '退款处理中'
}
export const money = value => `¥${(Number(value || 0) / 100).toFixed(2)}`
export const time = value =>
    value ? new Date(value * 1000).toLocaleString('zh-CN', {hour12 : false}) : '—'
export const businessPath = b => `/${b.kind === 'order' ? 'orders' : 'errands'}/${b.id}`
export const detailPath = b => `/detail/${b.kind}/${b.id}`
export const terminal = b => ['completed', 'cancelled'].includes(b.state)
export function toCents(value) {
  const text = String(value).trim()
  if (!/^\d+(\.\d{1,2})?$/.test(text)) throw new Error('金额最多保留两位小数')
  const [whole, fraction = ''] = text.split('.')
  return Number(whole) * 100 + Number(fraction.padEnd(2, '0'))
}
