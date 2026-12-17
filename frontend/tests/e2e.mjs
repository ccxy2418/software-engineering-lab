import {chromium, expect} from '@playwright/test'
import {spawn} from 'node:child_process'
import {mkdir, rm, writeFile} from 'node:fs/promises'
import path from 'node:path'
import {fileURLToPath} from 'node:url'
const frontend = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..')
const root = path.dirname(frontend)
const output = path.join(frontend, 'test-results')
               await mkdir(output, {recursive : true})
const database = path.join(output, `e2e-${Date.now()}.db`)
const port = Number(process.env.E2E_PORT || 18082), base = `http://127.0.0.1:${port}`
const server =
    spawn(path.join(root, 'backend/build/campus_server.exe'),
          [ '--db', database, '--port', String(port), '--seed', '--static', 'frontend/dist' ],
          {cwd : root, windowsHide : true, stdio : [ 'ignore', 'pipe', 'pipe' ]})
let serverLog = '', browser
server.stdout.on('data', data => serverLog += data)
server.stderr.on('data', data => serverLog += data)
const errors = [],
    results = []
    const record =
    name => {
      results.push(name);
      console.log(`PASS: ${name}`)
    }
    async function api(token, endpoint, body) {
      const response = await fetch(base + '/api' + endpoint, {
        method : body === undefined ? 'GET' : 'POST',
        headers : {
          'Content-Type' : 'application/json',
          ...(token ? {Authorization : `Bearer ${token}`} : {}),
          'Idempotency-Key' : crypto.randomUUID()
        },
        body : body === undefined ? undefined : JSON.stringify(body)
      })
      const data = await response.json()
      if (!response.ok) throw new Error(`${response.status} ${JSON.stringify(data)}`)
      return data.data
    }
    async function login(page, username) {
      await page
          .goto(base + '/#/login')
          await page
          .getByPlaceholder('请输入账号')
          .fill(username)
          await page
          .getByPlaceholder('请输入密码')
          .fill('Demo12345!')
          await page
          .getByRole('button', {name : '登录', exact : true})
          .click()
          await expect(page.getByRole('button', {name : '退出', exact : true}))
          .toBeVisible()
    }
    async function state(
        page, text) { await expect(page.getByTestId('business-state')).toHaveText(text) }
    async function screenshot(page, name, width = 1440) {
      await page
          .setViewportSize({width, height : width < 680 ? 844 : 1000})
          await expect(page.locator('.el-loading-mask:visible'))
          .toHaveCount(0)
          await page.screenshot(
              {path : path.join(output, name + '.png'), fullPage : true, animations : 'disabled'})
      const fits =
          await page.evaluate(() => document.documentElement.scrollWidth <= window.innerWidth + 1)
      expect(fits, `${name}: no horizontal page overflow`).toBe(true)
    }
    try {
  for (let i = 0; i < 150; i++) {
    if (server.exitCode !== null)
      throw new Error('Server exited: ' + serverLog)
      try {
        if ((await fetch(base + '/health')).ok)
          break
      } catch {
      }
    await new Promise(resolve => setTimeout(resolve, 200))
  }
  expect((await fetch(base)).headers.get('content-type')).toContain('text/html')
  // Use the installed Edge browser; no external browser download is needed on this Windows machine.
  browser =
      await chromium.launch({channel : process.env.PLAYWRIGHT_CHANNEL || 'msedge', headless : true})
  async function pageFor() {
    const context =
        await browser.newContext({viewport : {width : 1440, height : 1000}, locale : 'zh-CN'})
    const page = await context.newPage()
    page.on('pageerror', e => errors.push(e.message))
    return page
  }
  const customer = await pageFor(), merchant = await pageFor(), courier = await pageFor(),
      admin = await pageFor()
              await customer
                  .goto(base + '/#/login')
              await screenshot(customer, 'login-desktop')
              await screenshot(customer, 'login-mobile', 390)
              await login(customer, 'customer')
              await expect(customer.locator('.dish-card'))
                  .toHaveCount(2)
              await screenshot(customer, 'customer-home-mobile', 390)
              await screenshot(customer, 'customer-home-desktop')
              await customer
                  .getByRole('textbox', {name : '搜索菜品'})
                  .fill('Chicken')
              await customer
                  .getByRole('button', {name : '查询', exact : true})
                  .click()
              await expect(customer.locator('.dish-card'))
                  .toHaveCount(1)
              await customer
                  .getByRole('button', {name : '加入购物车'})
                  .click()
              await expect(customer.locator('.cart-count'))
                  .toHaveText('1')
              await customer
                  .goto(base + '/#/cart')
              await expect(customer.locator('.cart-line'))
                  .toHaveCount(1)
              await customer
                  .getByPlaceholder('楼栋、楼层、房间号')
                  .fill('北区宿舍 3 栋 201')
              await customer
                  .getByRole('button', {name : '获取结算报价'})
                  .click()
              await expect(customer.locator('.total'))
                  .toContainText('¥20.00')
              await screenshot(customer, 'customer-checkout-desktop')
              await screenshot(customer, 'customer-checkout-mobile', 390)
              await customer
                  .getByRole('button', {name : '确认报价并提交订单'})
                  .click()
              await state(customer, '待支付')
  const orderId = Number(customer.url().split('/').at(-1))
                  await customer
                      .getByRole('button', {name : /模拟付款/})
                      .click()
                  await state(customer, '待商家接单')
  record('顾客浏览、搜索、购物车、后端报价、下单和模拟付款（真实 UI + API）')
      await screenshot(customer, 'order-paid-mobile', 390)
      await login(merchant, 'merchant')
      await screenshot(merchant, 'merchant-desktop')
      await merchant
          .locator(`a[href="#/detail/order/${orderId}"]`)
          .click()
      await merchant
          .getByRole('button', {name : '接单并开始制作'})
          .click()
      await state(merchant, '制作中')
      await login(courier, 'courier')
      await expect(courier.locator('.task-card'))
          .toHaveCount(1)
      await screenshot(courier, 'courier-hall-desktop')
      await screenshot(courier, 'courier-hall-mobile', 390)
      await courier
          .getByRole('button', {name : '领取任务'})
          .click()
      await state(courier, '制作中')
      await expect(courier.getByRole('button', {name : '确认取餐'}))
          .toBeDisabled()
      await merchant
          .getByRole('button', {name : '确认出餐'})
          .click()
      await state(merchant, '待取餐')
      await courier
          .getByRole('button', {name : '刷新状态'})
          .click()
      await expect(courier.getByRole('button', {name : '确认取餐'}))
          .toBeEnabled()
      await courier
          .getByRole('button', {name : '确认取餐'})
          .click()
      await state(courier, '配送中')
      await courier
          .getByRole('button', {name : '标记已送达'})
          .click()
      await state(courier, '已送达')
      await customer
          .getByRole('button', {name : '刷新状态'})
          .click()
      await customer
          .getByRole('button', {name : '确认收货'})
          .click()
      await state(customer, '已完成')
  record('商家接单、制作时领取且禁止取餐、出餐、配送员取餐送达、顾客确认完成')
      await customer
          .goto(base + '/#/errands/new')
      await customer
          .getByPlaceholder('例如：北门 1 号柜')
          .fill('北门 1 号柜')
      await customer
          .getByPlaceholder('仅授权人员可见')
          .fill('E2E-8291')
      await customer
          .getByPlaceholder('餐品名称、包装特征，方便配送员核对')
          .fill('牛肉饭，白色餐袋')
      await customer
          .getByPlaceholder('便于联系的手机号')
          .fill('13800000000')
      await customer
          .getByPlaceholder('楼栋、楼层、房间号')
          .fill('北区宿舍 2 栋 301')
      await customer
          .locator('.el-checkbox')
          .filter({hasText : '我确认餐品已放入外卖柜'})
          .click()
      await expect(customer.getByRole('checkbox', {name : '我确认餐品已放入外卖柜'}))
          .toBeChecked()
      await screenshot(customer, 'errand-form-mobile', 390)
      await screenshot(customer, 'errand-form-desktop')
      await customer
          .getByRole('button', {name : '模拟付款并发布'})
          .click()
      await state(customer, '待领取')
  const errandId = Number(customer.url().split('/').at(-1))
                   await courier
                       .goto(base + '/#/courier')
                   await expect(courier.locator('.task-card'))
                       .toHaveCount(1)
                   await expect(courier.locator('body'))
                       .not
                       .toContainText('E2E-8291')
                   await expect(courier.locator('body'))
                       .not
                       .toContainText('13800000000')
                   await courier
                       .getByRole('button', {name : '领取任务'})
                       .click()
                   await state(courier, '已领取')
                   await courier
                       .getByRole('button', {name : '查看取餐资料'})
                       .click()
                   await expect(courier.getByTestId('pickup-code'))
                       .toHaveText('E2E-8291')
                   await courier
                       .getByRole('button', {name : '隐藏资料'})
                       .click()
                   await courier
                       .getByRole('button', {name : '确认取餐'})
                       .click()
                   await state(courier, '配送中')
                   await courier
                       .getByRole('button', {name : '标记已送达'})
                       .click()
                   await state(courier, '已送达')
                   await customer
                       .getByRole('button', {name : '刷新状态'})
                       .click()
                   await customer
                       .getByRole('button', {name : '确认收货'})
                       .click()
                   await state(customer, '已完成')
  const customerToken = await customer.evaluate(() => sessionStorage.getItem('campus.token'))
  const errand = await api(customerToken, `/errands/${errandId}`)
  expect(errand.settlement.amount).toBe(300)
  expect(errand.refund).toBeNull()
  record('柜代送发布、公开大厅隐私、领取后鉴权读码、取餐送达、收货与后台结算')
      // Exercise qualification review using a real customer application and the admin UI.
      await customer
          .goto(base + '/#/account')
      await customer
          .getByRole('button', {name : '申请配送资格'})
          .click()
      await expect(customer.locator('.panel'))
          .toContainText('待审核')
      await login(admin, 'admin')
      await screenshot(admin, 'admin-desktop')
  const reviewRow = admin
                        .locator('.el-table__row')
                        .filter({hasText : 'customer'})
                        .first()
                    await reviewRow
                        .getByRole('button', {name : '通过', exact : true})
                        .click()
                    await expect(reviewRow)
                        .toHaveCount(0)
  record('顾客申请配送资格与管理员审核通过（真实 UI + API）')
  // Check the privileged error workflow: seed an exceptional paid errand through real APIs,
  // then have the assigned administrator resolve and refund it in the browser.
  const other = await api('', '/auth/login', {username : 'customer2', password : 'Demo12345!'})
  const riderLogin = await api('', '/auth/login', {username : 'courier', password : 'Demo12345!'})
  const problem =
      await api(other.token, '/errands', {
        cabinet : '南门 2 号柜',
        pickup_code : 'E2E-PROBLEM',
        contact : '13900000000',
        description : '需核实餐品',
        area_id : 2,
        address : '南区 101',
        fee : 500,
        meal_in_cabinet : true
      })
      await api(riderLogin.token, `/errands/${problem.id}/claim`, {})
      await api(riderLogin.token, `/errands/${problem.id}/exception`, {reason : '柜内没有餐品'})
      await admin
          .getByRole('button', {name : '刷新数据'})
          .click()
      await admin
          .getByRole('tab', {name : '配送异常'})
          .click()
      await admin
          .locator(`a[href="#/detail/errand/${problem.id}"]`)
          .click()
      await admin
          .getByRole('button', {name : '领取异常处理'})
          .click()
      await expect(admin.getByRole('button', {name : '处理异常', exact : true}))
          .toBeVisible()
      await admin
          .getByRole('button', {name : '处理异常', exact : true})
          .click()
      await admin
          .getByRole('dialog')
          .getByRole('textbox', {name : '原因或说明'})
          .fill('核实柜内无餐，全额退还配送费')
      await admin
          .getByRole('button', {name : '提交处理'})
          .click()
      await state(admin, '已取消')
      await expect(admin.locator('.detail-list'))
          .toContainText([ '', '已退款' ])
  record('管理员领取异常、裁定全退、结案与退款展示（真实 UI + API）')
  // Stale-page claim: a second courier claims between the displayed hall and the click.
  const race = await api(other.token, '/errands', {
                 cabinet : '东门柜',
                 pickup_code : 'RACE-NEW',
                 contact : '13900000000',
                 description : '旧页面竞争测试',
                 area_id : 1,
                 address : '北区 103',
                 fee : 100,
                 meal_in_cabinet : true
               })
               await courier
                   .goto(base + '/#/courier')
               await expect(courier.locator('.task-card'))
                   .toHaveCount(1)
  const rider2 = await api('', '/auth/login', {username : 'courier2', password : 'Demo12345!'})
                 await api(rider2.token, `/errands/${race.id}/claim`, {})
                 await courier
                     .getByRole('button', {name : '领取任务'})
                     .click()
                 await expect(courier.locator('.feedback'))
                     .toBeVisible()
                 await expect(courier.locator('.task-card'))
                     .toHaveCount(0)
  record('旧页面抢单冲突显示后端原因并刷新大厅')
      // Merchant management is exercised through the actual Element Plus editor.
      await merchant
          .goto(base + '/#/merchant')
      await merchant
          .getByRole('tab', {name : '菜品与库存'})
          .click()
      await merchant
          .getByRole('button', {name : '编辑', exact : true})
          .first()
          .click()
      await merchant
          .getByRole('dialog')
          .getByRole('spinbutton', {name : '可售库存'})
          .fill('88')
      await merchant
          .getByRole('button', {name : '保存菜品'})
          .click()
      await expect(merchant.getByRole('dialog'))
          .toHaveCount(0)
      await expect(merchant.locator('.el-table__row').first())
          .toContainText('88')
      await screenshot(merchant, 'merchant-inventory-desktop')
  record('商家通过菜品编辑表单保存库存，后端数据与表格一致')
  // Ordinary pre-accept cancellation is a direct customer action, not a local UI state.
  const cancelOrder = await api(other.token, '/orders', {
    store_id : 1,
    area_id : 1,
    address : '北区 202',
    expected_delivery_fee : 200,
    items : [ {dish_id : 1, quantity : 1, expected_price : 1800} ]
  })
  const otherPage = await pageFor()
                    await login(otherPage, 'customer2')
                    await otherPage
                        .goto(base + `/#/detail/order/${cancelOrder.id}`)
                    await otherPage
                        .getByRole('button', {name : '申请取消', exact : true})
                        .click()
                    await otherPage
                        .getByRole('dialog')
                        .getByRole('textbox', {name : '原因或说明'})
                        .fill('临时改变用餐计划')
                    await otherPage
                        .getByRole('button', {name : '提交处理'})
                        .click()
                    await state(otherPage, '已取消')
  const cancelled = await api(other.token, `/orders/${cancelOrder.id}`)
  expect(cancelled.stock_restored).toBe(1)
  expect(cancelled.payment).toBeNull()
  record('顾客取消待支付订单，后端恢复库存且不产生退款')
  const retryOrder = await api(other.token, '/orders', {
                       store_id : 1,
                       area_id : 1,
                       address : '北区 203',
                       expected_delivery_fee : 200,
                       items : [ {dish_id : 1, quantity : 1, expected_price : 1800} ]
                     })
                     await api(other.token, `/orders/${retryOrder.id}/pay`, {})
                     await api(other.token, `/orders/${retryOrder.id}/cancel`,
                               {reason : '模拟退款失败待处理', simulate_refund_failure : true})
                     await admin
                         .goto(base + '/#/admin')
                     await admin
                         .getByRole('tab', {name : '退款处理'})
                         .click()
                     await admin
                         .locator(`a[href="#/detail/order/${retryOrder.id}"]`)
                         .click()
                     await admin
                         .getByRole('button', {name : '重试退款', exact : true})
                         .click()
                     await expect(admin.locator('.detail-list').last())
                         .toContainText('已退款')
                     await admin
                         .goto(base + '/#/admin')
                     await admin
                         .getByRole('tab', {name : '业务日志'})
                         .click()
                     await expect(admin.locator('.el-tab-pane:visible .el-table__row').first())
                         .toBeVisible()
                     await screenshot(admin, 'admin-logs-desktop')
                     await expect(admin.locator('body'))
                         .not.toContainText('E2E-8291')
  record('管理员从退款列表重试失败退款，并读取真实业务日志')
      // Direct browser navigation cannot open an administrator page for an unauthorized account.
      await customer
          .goto(base + '/#/admin')
      await expect(customer)
          .toHaveURL(base + '/#/')
  expect(errors, 'No unhandled browser exceptions').toEqual([])
  record('角色路由隔离、桌面与 390px 手机布局无横向溢出、无浏览器异常')
      await writeFile(path.join(output, 'results.json'), JSON.stringify({
        date : new Date().toISOString(),
        results,
        browserErrors : errors,
        screenshots : 'test-results/*.png'
      },
                                                                        null, 2))
} catch (error) {
  if (browser)
    for (const [index, context] of browser.contexts().entries()) {
      const page =
          context
              .pages()[0]
          if (page) await page
              .screenshot({path : path.join(output, `failure-${index}.png`), fullPage : true})
              .catch(() => {})
    }
  console.error(error)
  console.error(serverLog)
  process.exitCode = 1
} finally {
  await browser?.close()
  if (server.exitCode === null) {
    const exited = new Promise(resolve => server.once('exit', resolve));
    server.kill();
    await exited
  }
  for (const suffix of ['', '-wal', '-shm'])
    await rm(database + suffix, {force : true})
}
