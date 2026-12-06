using Abp.Domain.Entities.Auditing;
using Abp.Domain.Entities;
using System;
using System.Collections.Generic;
using System.ComponentModel.DataAnnotations;
using System.Linq;
using System.Text;
using System.Threading.Tasks;
using Castle.MicroKernel.SubSystems.Conversion;
using System.ComponentModel.DataAnnotations.Schema;

namespace RhyolitePos.Models
{
    public class Delivery : FullAuditedEntity<Guid>, IMustHaveTenant
    {
        public Guid OrderId { get; set; }
        [MaxLength(20)]
        public string ReceiptNo { get; set; }
        [MaxLength(30)]
        public string ShippingMethod { get; set; }
        public DateTime PickupTime { get; set; }
        public DateTime DeliveryTime { get; set; }
        [MaxLength(40)]
        public string DeliveryConfirmationId { get; set; }
        public bool IsDelivered { get; set; }
        public string RiderPhone { get; set; }
        public string RiderName { get; set; }
        public decimal Amount { get; set; }
        public string Status { get; set; }
        public string DestinationAddress { get; set; }
        [Column(TypeName = "jsonb")] public List<OrderItem> OrderItems { get; set; }
        public string BotChannelId { get; set; }
        public string BotChannel { get; set; }
        public int TenantId { get; set; }
    }
}
