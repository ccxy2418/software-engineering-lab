import {createRouter, createWebHashHistory} from 'vue-router'
import {user, refreshUser, roles, setRole, clearSession} from './session'
const router = createRouter({
  history : createWebHashHistory(),
  routes : [
    {path : '/login', component : () => import('./pages/Login.vue')},
    {path : '/', component : () => import('./pages/Home.vue'), meta : {role : 'customer'}},
    {path : '/cart', component : () => import('./pages/Cart.vue'), meta : {role : 'customer'}},
    {path : '/orders', component : () => import('./pages/Orders.vue'), meta : {role : 'customer'}},
    {
      path : '/errands/new',
      component : () => import('./pages/Errand.vue'),
      meta : {role : 'customer'}
    },
    {
      path : '/account',
      component : () => import('./pages/Account.vue'),
      meta : {role : 'customer'}
    },
    {
      path : '/merchant',
      component : () => import('./pages/Merchant.vue'),
      meta : {role : 'merchant'}
    },
    {path : '/courier', component : () => import('./pages/Courier.vue'), meta : {role : 'courier'}},
    {path : '/admin', component : () => import('./pages/Admin.vue'), meta : {role : 'admin'}},
    {
      path : '/detail/:kind(order|errand)/:id(\\d+)',
      component : () => import('./pages/Detail.vue')
    },
    {path : '/:pathMatch(.*)*', redirect : '/'},
  ]
})
router.beforeEach(async to => {
  if (to.path === '/login')
    return
        if (!sessionStorage.getItem('campus.token')) return '/login'
    if (!user.value) {
      try {
        await refreshUser()
      } catch {
        clearSession();
        return '/login'
      }
    }
  if (to.meta.role && !roles.value.includes(to.meta.role))
    return '/'
    if (to.meta.role) setRole(to.meta.role)
})
window.addEventListener('campus:expired', () => {
  clearSession();
  router.replace('/login')
})
export default router
