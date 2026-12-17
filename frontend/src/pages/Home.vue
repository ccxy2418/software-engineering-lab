<script setup>
import {onMounted, reactive, ref} from 'vue'
import {Bowl, Box, ArrowRight, Search, Plus, Location} from '@element-plus/icons-vue'
import {api} from '../api'
import {money, toCents} from '../domain'
import {useAction, useLoader} from '../composables'
import Feedback from '../components/Feedback.vue'
const stores = ref([]), dishes = ref([]), cart = ref([]), offset = ref(0)
const filter = reactive(
    {store_id : '', keyword : '', category : '', min : '', max : '', open : '', on_sale : 1})
const {busy, error, run, retry} = useAction()
const {loading, loadError, load} = useLoader(async () => {
  const query = {...filter, offset : offset.value};
  delete query.min;
  delete query.max
  if (filter.min !== '') query.price_min = toCents(filter.min)
  if (filter.max !== '') query.price_max = toCents(filter.max);
  [stores.value, dishes.value, cart.value] =
      await Promise.all([ api.get('/stores'), api.get('/dishes', query), api.get('/cart') ])
})
onMounted(load)
function search() {
  offset.value = 0;
  load()
}
function add(dish) {
  const quantity = (cart.value.find(i => i.dish_id === dish.id)?.quantity || 0) + 1;
  run(() => api.post('/cart', {dish_id : dish.id, quantity}), load, load)
}
function selectStore(id) {
  filter.store_id = filter.store_id === id ? '' : id;
  search()
}
function scrollMenu() { document.getElementById('menu')?.scrollIntoView({behavior : 'smooth'}) }
</script>
<template><div class="page-heading">
  <div>
    <span class="eyebrow">CAMPUS, SERVED FRESH</span>
    <h1>今天，想吃点什么？</h1>
    <p>从校内小店，到宿舍门口。</p>
  </div>
  <router-link to="/cart">
    <el-button size="large">购物车 <span class="cart-count">{{ cart.length }}</span>
  </el-button>
</router-link>
</div>
<div class="entry-grid">
  <section class="food-hero">
    <div>
      <span class="hero-label">校内点餐</span>
      <h2>把好好吃饭，<br>交给熟悉的小店。</h2>
      <p>现做餐食 · 校园配送 · 安心收货</p>
      <a href="#menu" class="hero-link" @click.prevent="scrollMenu">逛逛今日菜单 <el-icon>
        <ArrowRight />
      </el-icon>
    </a>
  </div>
  <div class="bowl-art" aria-hidden="true">
    <div class="food-circle">
      <i>
      </i>
      <i>
      </i>
      <i>
      </i>
      <i>
      </i>
      <i>
      </i>
      <i>
      </i>
    </div>
    <div class="chopstick one">
    </div>
    <div class="chopstick two">
    </div>
    <span class="art-stamp">热饭<br>日常</span>
  </div>
</section>
<router-link to="/errands/new" class="errand-entry">
  <div class="errand-symbol">
    <el-icon>
      <Box />
    </el-icon>
  </div>
  <span class="hero-label">外卖柜代送</span>
  <h2>餐已入柜？<br>找人帮你送。</h2>
  <p>发布一单，让热饭少等一会。</p>
  <span class="hero-link">发布柜代送 <el-icon>
    <ArrowRight />
  </el-icon>
</span>
</router-link>
</div>
<section id="menu">
  <div class="section-heading">
    <h2>校内好味道 <span>每日一餐，认真对待</span>
  </h2>
  <span class="muted">
    <el-icon>
      <Location />
    </el-icon> 校内配送</span>
  </div>
  <Feedback :error="loadError" :busy="loading" @retry="load" />
  <Feedback :error="error" :busy="busy" @retry="retry" />
  <div class="store-strip">
    <button :class="{selected:!filter.store_id}" @click="selectStore('')">全部店铺</button>
    <button v-for="s in stores" :key="s.id" :class="{selected:filter.store_id===s.id}" @click="selectStore(s.id)">{{ s.name }}<span>{{ s.open ? `配送 ${money(s.delivery_fee)}` : '暂停营业' }}</span>
  </button>
</div>
<el-form class="filter-bar" @submit.prevent="search">
  <el-input v-model="filter.keyword" aria-label="搜索菜品" placeholder="搜索喜欢的菜品" :prefix-icon="Search" clearable />
  <el-input v-model="filter.category" aria-label="菜品分类" placeholder="菜品分类" clearable />
  <div class="price-range">
    <el-input v-model="filter.min" aria-label="最低价格" placeholder="最低 ¥" />
    <span>—</span>
    <el-input v-model="filter.max" aria-label="最高价格" placeholder="最高 ¥" />
  </div>
  <el-select v-model="filter.open" aria-label="营业状态">
    <el-option label="全部营业状态" value="" />
    <el-option label="营业中" :value="1" />
    <el-option label="暂停营业" :value="0" />
  </el-select>
  <el-button type="primary" native-type="submit">查询</el-button>
</el-form>
<div v-loading="loading" class="dish-grid">
  <article v-for="(d,index) in dishes" :key="d.id" class="dish-card">
    <div class="dish-visual" :class="`dish-tone-${index%3}`">
      <el-icon>
        <Bowl />
      </el-icon>
      <span>{{ d.category }}</span>
    </div>
    <div class="dish-body">
      <div class="row">
        <small>{{ d.store_name }}</small>
        <el-tag v-if="!d.open" type="info" size="small">暂停营业</el-tag>
      </div>
      <h3>{{ d.name }}</h3>
      <p>现有库存 {{ d.stock }} 份 <span v-if="!d.on_sale">· 已下架</span>
    </p>
    <div class="row">
      <strong class="price">{{ money(d.price) }}</strong>
      <el-button type="primary" :icon="Plus" :loading="busy" :disabled="!d.open || !d.on_sale || d.stock<1" @click="add(d)">加入购物车</el-button>
    </div>
  </div>
</article>
</div>
<el-empty v-if="!loading && !dishes.length" description="没有找到匹配的菜品，换个条件试试" />
<div class="pagination">
  <el-button :disabled="offset===0 || loading" @click="offset-=20;load()">上一页</el-button>
  <span>第 {{ offset/20+1 }} 页</span>
  <el-button :disabled="dishes.length<20 || loading" @click="offset+=20;load()">下一页</el-button>
</div>
</section></template>
