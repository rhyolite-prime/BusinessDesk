using Abp.Domain.Entities.Auditing;
using Abp.Domain.Entities;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using System.Threading.Tasks;

namespace RhyolitePos.Models
{
    public class RefundAndReturn : FullAuditedEntity<Guid>, IMustHaveTenant
    {
        public string RequestNo { get; set; }
        public string ReceiptNo { get; set; }
        public Guid OrderId { get; set; }
        public string CustomerPhoneNo { get; set; }
        public string CustomerName { get; set; }
        public string OrderGuid { get; set; }
        public Guid ItemId { get; set; }
        public string ItemName { get; set; }
        public string Sku { get; set; }
        public string ItemQr { get; set; }
        public int Quantity { get; set; }
        public string ReasonForReturnOrExchange { get; set; }
        public string RequestedAction { get; set; }
        public int TenantId { get; set; }

    }
}
