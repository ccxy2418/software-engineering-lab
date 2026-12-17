import {ref, computed} from 'vue'
import {api} from './api'
export const user = ref(null)
export const role = ref(sessionStorage.getItem('campus.role') || 'customer')
export const roleNames = {
  customer : '顾客',
  merchant : '商家',
  courier : '配送员',
  admin : '管理员'
}
export const roles =
    computed(() => ['customer', ...(user.value?.merchant ? [ 'merchant' ] : []),
                    ...(user.value?.qualification === 'active' ? [ 'courier' ] : []),
                    ...(user.value?.admin ? [ 'admin' ] : [])])
export function setRole(value) {
  role.value = value;
  sessionStorage.setItem('campus.role', value)
}
export function clearSession() {
  user.value = null;
  sessionStorage.removeItem('campus.token');
  setRole('customer')
}
export async function refreshUser() {
  user.value = await api.get('/me');
  return user.value
}
export async function login(body) {
  const result = await api.post('/auth/login', body)
  sessionStorage.setItem('campus.token', result.token)
      await refreshUser()
  setRole(user.value.admin ? 'admin'
          : user.value.merchant ? 'merchant'
          : user.value.qualification === 'active' ? 'courier'
                                                  : 'customer')
}
export const homeFor = (value) =>
    ({customer : '/', merchant : '/merchant', courier : '/courier', admin : '/admin'})[value]
