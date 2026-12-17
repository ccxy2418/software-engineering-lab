<script setup>
import {computed, onMounted, ref, watch} from 'vue'
import {useRouter} from 'vue-router'
import {api} from '../api'
import {money, detailPath} from '../domain'
import {useAction, useLoader} from '../composables'
import Feedback from '../components/Feedback.vue'
const router = useRouter(), items = ref([]), stores = ref([]), areas = ref([]), storeId = ref(null),
      areaId = ref(null), address = ref(''), quote = ref(null)
let confirmedBody = null
const group = computed(() => items.value.filter(i => i.store_id === storeId.value))
const storeOptions =
    computed(() => stores.value.filter(s => items.value.some(i => i.store_id === s.id)))
const {busy, error, uncertain, run, retry} = useAction()
const {loading,loadError,load}=useLoader(async()=>{
  ;
  [items.value, stores.value, areas.value] =
    await Promise.all([ api.get('/cart'), api.get('/stores'), api.get('/areas') ])
  if (!storeOptions.value.some(s => s.id === storeId.value))
    storeId.value = storeOptions.value[0]?.id
  if (!areaId.value)
    areaId.value = areas.value[0]?.id
  quote.value = null;
  confirmedBody = null
})
onMounted(load)
watch([ storeId, areaId, address ], () => {
  quote.value = null;
  confirmedBody = null
})
function update(item, quantity) {
  quote.value = null;
  const body = {dish_id : item.dish_id, quantity};
  run(() => api.post('/cart', body), load, load)
}
function getQuote() {
  const store = stores.value.find(s => s.id === storeId.value)
  const body = {
    store_id : storeId.value,
    area_id : areaId.value,
    address : address.value,
    expected_delivery_fee : store?.delivery_fee,
    items :
    group.value.map(i => ({dish_id : i.dish_id, quantity : i.quantity, expected_price : i.price}))
  }
  run(() => api.post('/orders/quote', body), result => {
    quote.value = result;
    confirmedBody = structuredClone(body)
  }, load)
}
function submit() {
  if (!confirmedBody)
    return;
  const body = structuredClone(confirmedBody);
  run(() => api.post('/orders', body), b => router.push(detailPath(b)), load)
}
</script>
<template><div class="page-heading">
  <div>
    <span class="eyebrow">YOUR DAILY TABLE</span>
    <h1>购物车</h1>
    <p>每家店铺单独结算，付款前再确认一次。</p>
  </div>
  <router-link to="/">
    <el-button>继续选购</el-button>
  </router-link>
</div>
<Feedback :error="loadError" @retry="load" />
<Feedback :error="error" :busy="busy" @retry="retry" />
<el-empty v-if="!items.length && !loading" description="购物车还是空的，先去挑一份喜欢的餐吧" />
<div v-else class="checkout-grid" v-loading="loading">
  <section class="panel">
    <h2>已选餐品</h2>
    <el-select v-model="storeId" aria-label="结算店铺" :disabled="busy||uncertain">
      <el-option v-for="s in storeOptions" :key="s.id" :label="s.name" :value="s.id" />
    </el-select>
    <div v-for="item in group" :key="item.dish_id" class="cart-line">
      <div>
        <h3>{{ item.name }}</h3>
        <span class="muted">当前单价 {{ money(item.price) }}</span>
        <p v-if="!item.on_sale||item.stock<item.quantity" class="danger-text">菜品已下架或库存不足，请调整后结算</p>
      </div>
      <div class="cart-controls">
        <el-input-number :model-value="item.quantity" :min="1" :max="1000" :disabled="busy||uncertain" :aria-label="`${item.name}数量`" @change="v=>v&&update(item,v)" />
        <el-button text type="danger" :disabled="busy||uncertain" @click="update(item,0)">移除</el-button>
      </div>
    </div>
  </section>
  <section class="panel checkout-summary">
    <h2>送到哪里？</h2>
    <el-form label-position="top" :disabled="busy||uncertain" @submit.prevent="getQuote">
      <el-form-item label="配送区域">
        <el-select v-model="areaId" aria-label="配送区域">
          <el-option v-for="a in areas" :key="a.id" :label="a.name" :value="a.id" />
        </el-select>
      </el-form-item>
      <el-form-item label="详细地址">
        <el-input v-model="address" placeholder="楼栋、楼层、房间号" maxlength="100" />
      </el-form-item>
      <el-button native-type="submit" class="full-width" :loading="busy" :disabled="!address.trim()||!group.length">获取结算报价</el-button>
    </el-form>
    <template v-if="quote">
      <div class="quote-lines">
        <div v-for="line in quote.items" :key="line.dish_id" class="row">
          <span>{{ line.name }} × {{ line.quantity }}</span>
          <span>{{ money(line.subtotal) }}</span>
        </div>
        <div class="row">
          <span>商品金额</span>
          <span>{{ money(quote.goods_amount) }}</span>
        </div>
        <div class="row">
          <span>配送费</span>
          <span>{{ money(quote.fee) }}</span>
        </div>
        <div class="row total">
          <strong>应付合计</strong>
          <strong>{{ money(quote.amount) }}</strong>
        </div>
      </div>
      <el-button type="primary" size="large" class="full-width" :loading="busy" :disabled="uncertain" @click="submit">确认报价并提交订单</el-button>
    </template>
    <p class="muted small">报价以当前菜品为准。提交后保留库存 10 分钟，请及时完成模拟付款。</p>
  </section>
</div></template>
