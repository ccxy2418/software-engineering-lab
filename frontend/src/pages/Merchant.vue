<script setup>
import {ref, reactive, computed, onMounted} from 'vue'
import {api} from '../api'
import {money, toCents} from '../domain'
import {useLoader, useAction} from '../composables'
import OrderCards from '../components/OrderCards.vue'
import Feedback from '../components/Feedback.vue'
const stores = ref([]), storeId = ref(null), orders = ref([]), dishes = ref([]),
    tab = ref('orders'), filter = ref('pending_accept'), offset = ref(0), editor = ref(false),
    editId = ref(null)
const form = reactive({name : '', category : '', price : '', stock : 0, on_sale : true})
const current = computed(() => stores.value.find(s => s.id === storeId.value))
const list = computed(() => orders.value.filter(b => b.store_id === storeId.value &&
                                                     (!filter.value || b.state === filter.value)))
const {busy, error, uncertain, run, retry} = useAction()
const {loading, loadError, load} = useLoader(async () => {
  stores.value = await api.get('/stores/mine');
  storeId.value ||= stores.value[0]?.id
  orders.value = await api.get('/orders', {scope : 'merchant'})
  dishes.value = storeId.value
                     ? (await api.get('/dishes', {store_id : storeId.value, offset : offset.value}))
                     : []
})
onMounted(load)
function edit(d) {
  editId.value = d?.id;
  Object.assign(form, {
    name : d?.name || '',
    category : d?.category || '',
    price : d ? (d.price / 100).toFixed(2) : '',
    stock : d?.stock || 0,
    on_sale : d ? Boolean(d.on_sale) : true
  });
  editor.value = true
}
function save() {
  let body;
  try {
    body = {...form, price : toCents(form.price), store_id : storeId.value }
  } catch (e) {
    error.value = e.message;
    return
  }
  const endpoint = editId.value ? `/dishes/${editId.value}` : '/dishes';
  run(() => api.post(endpoint, body), async () => {
    editor.value = false;
    await load()
  }, load)
}
function toggle() {
  const id = storeId.value, body = {open : !current.value.open};
  run(() => api.post(`/stores/${id}`, body), load, load)
}
</script>
<template><div class="page-heading">
  <div>
    <span class="eyebrow">MERCHANT WORKSPACE</span>
    <h1>把每一餐，做好。</h1>
    <p>及时接单，安心出餐。</p>
  </div>
  <el-button :loading="loading" @click="load">刷新工作台</el-button>
</div>
<Feedback :error="loadError" @retry="load" />
<Feedback :error="error" :busy="busy" @retry="retry" />
<el-empty v-if="!stores.length&&!loading" description="当前账号没有关联店铺" />
<template v-if="current">
  <div class="merchant-toolbar panel row wrap">
    <div class="actions">
      <el-select v-model="storeId" aria-label="本店选择" @change="offset=0;load()">
        <el-option v-for="s in stores" :key="s.id" :label="s.name" :value="s.id" />
      </el-select>
      <el-tag :type="current.open?'success':'info'">{{ current.open?'营业中':'暂停营业' }}</el-tag>
    </div>
    <el-button :loading="busy" @click="toggle">{{ current.open?'暂停营业':'恢复营业' }}</el-button>
  </div>
  <div class="stats-grid">
    <div class="stat-card">
      <span>待接单</span>
      <strong>{{ orders.filter(b=>b.store_id===storeId&&b.state==='pending_accept').length }}</strong>
      <small>请在付款后 5 分钟内处理</small>
    </div>
    <div class="stat-card">
      <span>待出餐</span>
      <strong>{{ orders.filter(b=>b.store_id===storeId&&b.state==='preparing').length }}</strong>
      <small>制作完成后通知配送员取餐</small>
    </div>
    <div class="stat-card">
      <span>配送费</span>
      <strong>{{ money(current.delivery_fee) }}</strong>
      <small>单店订单，成交时保存快照</small>
    </div>
  </div>
  <section class="panel" v-loading="loading">
    <el-tabs v-model="tab">
      <el-tab-pane label="订单处理" name="orders">
        <el-radio-group v-model="filter" class="state-tabs">
          <el-radio-button value="pending_accept">待接单</el-radio-button>
          <el-radio-button value="preparing">待出餐</el-radio-button>
          <el-radio-button value="ready">待取餐</el-radio-button>
          <el-radio-button value="">全部</el-radio-button>
        </el-radio-group>
        <OrderCards :items="list" />
      </el-tab-pane>
      <el-tab-pane label="菜品与库存" name="dishes">
        <div class="section-heading">
          <h3>本店菜单</h3>
          <el-button type="primary" @click="edit()">新增菜品</el-button>
        </div>
        <el-table :data="dishes" stripe>
          <el-table-column prop="name" label="菜品" min-width="180" />
          <el-table-column prop="category" label="分类" min-width="100" />
          <el-table-column label="价格" width="110">
            <template #default="{row}">{{ money(row.price) }}</template>
          </el-table-column>
          <el-table-column prop="stock" label="可售库存" width="100" />
          <el-table-column label="售卖状态" width="100">
            <template #default="{row}">
              <el-tag :type="row.on_sale?'success':'info'">{{ row.on_sale?'上架':'下架' }}</el-tag>
            </template>
          </el-table-column>
          <el-table-column label="操作" width="110" fixed="right">
            <template #default="{row}">
              <el-button text type="primary" @click="edit(row)">编辑</el-button>
            </template>
          </el-table-column>
        </el-table>
        <div class="pagination">
          <el-button :disabled="!offset" @click="offset-=20;load()">上一页</el-button>
          <span>第 {{ offset/20+1 }} 页</span>
          <el-button :disabled="dishes.length<20" @click="offset+=20;load()">下一页</el-button>
        </div>
      </el-tab-pane>
    </el-tabs>
  </section>
</template>
<el-dialog v-model="editor" :title="editId?'编辑菜品':'新增菜品'" width="520px" :close-on-click-modal="false">
  <el-form label-position="top" :disabled="busy||uncertain" @submit.prevent="save">
    <el-form-item label="菜品名称">
      <el-input v-model="form.name" maxlength="60" />
    </el-form-item>
    <el-form-item label="分类">
      <el-input v-model="form.category" maxlength="30" />
    </el-form-item>
    <div class="form-grid">
      <el-form-item label="价格（元）">
        <el-input v-model="form.price" inputmode="decimal" />
      </el-form-item>
      <el-form-item label="可售库存">
        <el-input-number v-model="form.stock" :min="0" :max="1000" :precision="0" />
      </el-form-item>
    </div>
    <el-form-item label="上架状态">
      <el-switch v-model="form.on_sale" />
    </el-form-item>
    <el-button type="primary" native-type="submit" :loading="busy" :disabled="!form.name.trim()||!form.category.trim()">保存菜品</el-button>
  </el-form>
  <Feedback :error="error" @retry="retry" />
</el-dialog></template>
